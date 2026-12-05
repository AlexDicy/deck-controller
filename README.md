# deck-controller

Control Discord and Home Assistant from an Intech Studio EF44, with the EF44's LEDs as feedback.
Written in [Ens](../ens).

## Status

Early: the daemon bridges Discord, Home Assistant, the EF44's LEDs and per-application volume. It
builds on Ens 0.19, where a C callback can receive an Ens function. MIDI input and the native
settings window are the work that remains. See `PLAN.md` for the findings and phases.

## Layout

```
ens.package          the workspace: core (library), cli, gui
core/ens.package     the library's manifest: ens version, native libraries
cli/src/main.ens     deckcontroller-cli.exe: configuration commands and probes (console)
gui/src/main.ens     DeckController.exe: the daemon, no console window (what the logon task starts)
core/src/bridge.ens       the daemon loop, and the commands that share its plumbing
core/src/config.ens       credentials and connections: where the file lives, defaults, load and save
core/src/deck.ens         the panel: LED controllers, state colours, gesture mappings
core/src/midi.ens         pure MIDI message helpers
core/src/mqtt.ens         MQTT 3.1.1 packet codec (encoder + parser)
core/src/ha.ens           Home Assistant MQTT discovery payloads
core/tests/          unit tests for the library
tools/autostart.ps1  register/unregister the logon task
PLAN.md              findings, architecture, phases, open questions
```

## Build and test

The per-application volume helper is C, because WASAPI is COM and a COM call is an indirect call
through a vtable slot that Ens cannot make. So the build has two halves:

```sh
build.cmd        # builds tools/mixer.lib, then deckcontroller-cli.exe and DeckController.exe
dev.cmd test     # runs the unit tests
dev.cmd check    # problems only
dev.cmd build    # just the Ens half
```

The `mixer` library is named by a path relative to the folder the build runs from, so build from the
repository root (`dev.cmd` and `build.cmd` do that). `dev.cmd` also puts the 0.19 toolchain first on
PATH, because an older `ens` on PATH rejects the `subsystem` line in `gui/ens.package`.

## Mixer

Per-application volume, keyed on the executable's base name so it survives updates — Discord keeps
itself in versioned folders, but the process is always `Discord.exe`.

```sh
./deckcontroller-cli.exe mix-list                    # every audio session, with its name and level
./deckcontroller-cli.exe mix-set Discord.exe 45      # every session of that name
./deckcontroller-cli.exe mix-mute Discord.exe 1
```

A name matches every session that owns it, because one application can open several sessions.

## Configuration

Two files live in `%APPDATA%\deck-controller\` (roaming), and the first run writes both:

- **`config.json`** — credentials and connections: the Discord application id and secret, MQTT broker
  details, MIDI port names. Keep it private.
- **`deck.json`** — what the panel is made of: the LED controllers, the three state colours, and the
  gesture-to-action mappings. Safe to share or keep in version control.

```sh
./deckcontroller-cli.exe config-path    # print where the files are
./deckcontroller-cli.exe init-config    # write them if missing, then report what still needs filling in
./deckcontroller-cli.exe config-show    # print the resolved settings
```

Edit `deck.json` to retune colours or remap a control; the daemon reads it on every repaint, so a
change takes effect without a restart.

## Probe mode

The current `main.ens` is a diagnostic tool. Each argument runs one probe:

```sh
./deckcontroller-cli.exe midi          # list MIDI ports and their names
./deckcontroller-cli.exe open          # open MIDI out port 1 (EF44) and send a note
./deckcontroller-cli.exe sysex         # send a SysEx message (prepare + long message + unprepare)
./deckcontroller-cli.exe pipes         # try \\\\.\\pipe\\discord-ipc-0..9
./deckcontroller-cli.exe sock          # WSAStartup + socket + connect to 1.1.1.1:80
./deckcontroller-cli.exe mqtt-selftest # MQTT over loopback against a stub broker
./deckcontroller-cli.exe mqtt-live     # MQTT against test.mosquitto.org:1883
./deckcontroller-cli.exe cbfree        # pass a capture-free lambda to EnumWindows as a C callback
```

## Autostart

```sh
./deckcontroller-cli.exe autostart install   # register the per-user logon task
./deckcontroller-cli.exe autostart status    # report what is registered
./deckcontroller-cli.exe autostart remove    # remove it
```

Per-user and at logon, with no administrator rights, because Discord IPC lives in the user's
session. The task runs `controller.exe run`, is hidden, has no execution time limit, and restarts
three times a minute apart if it exits. `tools/autostart.ps1` defines the task, so it lives in one
place rather than being duplicated in the binary; the command exits non-zero when it fails.

## Environment

- Windows x64, `ens` 0.18 on PATH.
- Links `winmm`, `ws2_32`, `user32`; `kernel32`, `shell32` and the C runtime are linked by default.
  Non-default libraries are resolved by lld-link from the installed Windows SDK / Visual Studio, or
  from the folders `LIB` names.
