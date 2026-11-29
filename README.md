# deck-controller

Control Discord and Home Assistant from an Intech Studio EF44, with the EF44's LEDs as feedback.
Written in [Ens](../ens).

## Status

Early: the project builds, the infrastructure is proven, and there is a probe mode. See `PLAN.md`
for the full findings, architecture and phases, and the one toolchain blocker (a C callback cannot
receive an Ens function).

## Layout

```
ens.package         package manifest (ens version, native libraries)
src/main.ens        entry point + probe mode
src/midi.ens        pure MIDI message helpers
tests/midi_test.ens unit tests
PLAN.md             findings, architecture, phases, open questions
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
./controller.exe midi     # list MIDI ports and their names
./controller.exe open     # open MIDI out port 1 (EF44) and send a note
./controller.exe pipes    # try \\\\.\\pipe\\discord-ipc-0..9
./controller.exe sock     # WSAStartup + socket + connect to 1.1.1.1:80
./controller.exe cbfree   # pass a capture-free lambda to EnumWindows (crashes: see PLAN.md)
./controller.exe cbcap    # same, with a capturing lambda
```

## Environment

- Windows x64, `ens` 0.18 on PATH.
- Links `winmm`, `ws2_32`, `user32`; `kernel32`, `shell32` and the C runtime are linked by default.
  Non-default libraries are resolved by lld-link from the installed Windows SDK / Visual Studio, or
  from the folders `LIB` names.
