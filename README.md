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
src/config.ens       settings: where the file lives, defaults, load and save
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

Settings live in `%APPDATA%\deck-controller\config.json` (roaming). The first run writes a file with
every key present; fill in the Discord application id and the MQTT broker details.

```sh
./controller.exe config-path    # print where the file is
./controller.exe init-config    # write it if missing, then report what still needs filling in
./controller.exe config-show    # print the resolved settings
```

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
powershell -ExecutionPolicy Bypass -File tools/autostart.ps1 -Install
powershell -ExecutionPolicy Bypass -File tools/autostart.ps1 -Status
powershell -ExecutionPolicy Bypass -File tools/autostart.ps1 -Uninstall
```

Per-user and at logon, with no administrator rights, because Discord IPC lives in the user's
session. The task runs `controller.exe run`, is hidden, has no execution time limit, and restarts
three times a minute apart if it exits.

## Environment

- Windows x64, `ens` 0.18 on PATH.
- Links `winmm`, `ws2_32`, `user32`; `kernel32`, `shell32` and the C runtime are linked by default.
  Non-default libraries are resolved by lld-link from the installed Windows SDK / Visual Studio, or
  from the folders `LIB` names.
