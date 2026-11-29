# deck-controller

Control Discord and Home Assistant from an Intech Studio EF44, with the EF44's LEDs as feedback.
Written in [Ens](../ens).

## Status

Early: the project builds, the infrastructure is proven, and there is a probe mode. See `PLAN.md`
for the full findings, architecture and phases, and the one toolchain blocker (a C callback cannot
receive an Ens function).

## Layout

```
ens.package          package manifest (ens version, native libraries)
src/main.ens         entry point + probe mode
src/config.ens       credentials and connections: where the file lives, defaults, load and save
src/deck.ens         the panel: LED controllers, state colours, gesture mappings
src/midi.ens         pure MIDI message helpers
src/mqtt.ens         MQTT 3.1.1 packet codec (encoder + parser)
src/ha.ens           Home Assistant MQTT discovery payloads
tests/               unit tests for all four
tools/autostart.ps1  register/unregister the logon task
PLAN.md              findings, architecture, phases, open questions
```

## Build and test

```sh
ens build           # writes controller.exe
ens test            # runs the unit tests
ens check           # problems only
```

## Configuration

Two files live in `%APPDATA%\deck-controller\` (roaming), and the first run writes both:

- **`config.json`** — credentials and connections: the Discord application id and secret, MQTT broker
  details, MIDI port names. Keep it private.
- **`deck.json`** — what the panel is made of: the LED controllers, the three state colours, and the
  gesture-to-action mappings. Safe to share or keep in version control.

```sh
./controller.exe config-path    # print where the files are
./controller.exe init-config    # write them if missing, then report what still needs filling in
./controller.exe config-show    # print the resolved settings
```

Edit `deck.json` to retune colours or remap a control; the daemon reads it on every repaint, so a
change takes effect without a restart.

## Probe mode

The current `main.ens` is a diagnostic tool. Each argument runs one probe:

```sh
./controller.exe midi          # list MIDI ports and their names
./controller.exe open          # open MIDI out port 1 (EF44) and send a note
./controller.exe sysex         # send a SysEx message (prepare + long message + unprepare)
./controller.exe pipes         # try \\\\.\\pipe\\discord-ipc-0..9
./controller.exe sock          # WSAStartup + socket + connect to 1.1.1.1:80
./controller.exe mqtt-selftest # MQTT over loopback against a stub broker
./controller.exe mqtt-live     # MQTT against test.mosquitto.org:1883
./controller.exe cbfree        # pass a capture-free lambda to EnumWindows (crashes: see PLAN.md)
./controller.exe cbcap         # same, with a capturing lambda
```

## Autostart

```sh
./controller.exe autostart install   # register the per-user logon task
./controller.exe autostart status    # report what is registered
./controller.exe autostart remove    # remove it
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
