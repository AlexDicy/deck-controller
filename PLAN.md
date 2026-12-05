# deck-controller — plan and findings

An Ens project that turns an Intech Studio **EF44** into a deck for Discord + Home Assistant, runs at
logon, stays lightweight, and is configured through a small native UI.

## Requirements

1. Talk to the EF44 over MIDI (read its controls, drive its LEDs).
2. Control Discord: toggle mute / deafen, and mirror Discord's live voice state on the EF44 LEDs.
3. Set the brightness of the EF44 LEDs.
4. Speak MQTT to Home Assistant, so one encoder reads as a sensor there.
5. Start at boot, and stay lightweight (one small process, no service).
6. A simple **native** configuration UI (added after the first pass).

## What I verified on this machine (all built and run, not inferred)

Toolchain: `ens 0.18.0-beta windows/x64` in PATH; a hand-written package builds and tests.

| Probe | Result |
| --- | --- |
| `ens build` / `ens check` / `ens test` on a package in `D:\Dev\deck-controller` | works (`4/4 tests passed`) |
| FFI to a non-default system DLL (`winmm`, `ws2_32`, `user32`) | links and runs |
| `midiInGetNumDevs()` / `midiOutGetNumDevs()` | 1 in, 2 out |
| EF44 port names (`midiInGetDevCapsW`) | **"Intech Grid MIDI"** — MIDI **IN index 0**, MIDI **OUT index 1** |
| MIDI out: `midiOutOpen` + `midiOutShortMsg` + `midiOutClose` | return 0 (success) → **LED driving path works** |
| Named pipe: `CreateFileA("\\\\.\\pipe\\discord-ipc-0")` | opens (lastError 0) → **Discord IPC reachable with kernel32 alone** |
| TCP: `WSAStartup` + `socket` + `connect(1.1.1.1:80)` | all 0 → **MQTT-over-TCP path works** |
| `EnumWindows` with an Ens lambda as the C callback | **segfault** (capture-free and capturing) |
| SysEx out: `midiOutPrepareHeader` + `midiOutLongMsg` + `midiOutUnprepareHeader` | all return 0 → **SysEx LED messages are possible** |
| Config file location | `C:\Users\Alex\AppData\Roaming\deck-controller\config.json`, written and read back |
| Discord IPC handshake against the live client | opcode 1, `DISPATCH` / `READY` — the app id in the config is accepted |
| Discord `GET`/`SET_VOICE_SETTINGS` and `SUBSCRIBE` | **all accepted**, once authenticated |
| Discord `AUTHORIZE` | returns a code; `AUTHENTICATE` rejects that code itself (`4009`), so the HTTPS exchange is required |
| HTTPS from Ens (WinINet, `src/http.ens`) | POST to `discord.com/api/oauth2/token` returns a real access token and Discord's own error JSON for a bad secret |
| Home Assistant publish to the real broker | 13 retained discovery payloads + availability, read back — 0 failures; **confirmed visible in Home Assistant** |
| MQTT against `test.mosquitto.org:1883` | connect, subscribe, publish and read back, ping — 0 failures |
| Per-user logon task | registered, inspected and removed; `MSFT_TaskLogonTrigger`, Limited, hidden |
| `ens test` | 37/37 pass |

Two marshalling facts learned the hard way:

- A `string` argument crosses the FFI as a **UTF-8/ANSI** NUL-terminated buffer, so the `…W` (wide)
  variants of Win32 calls get a broken path. Use `…A`, or build a UTF-16 `byte[]` by hand (the
  device-name probe does the latter for `midiOutGetDevCapsW`, whose output buffer we own).
- An integer literal does not adapt to a `uint` parameter across the FFI boundary; a value past
  `int` range needs an explicit cast (`0xC0000000L as uint`).

## Blocker (resolved in Ens 0.19): a C callback cannot receive an Ens function

> Fixed by Ens #331: a function value passed directly to an `external` function now crosses as a
> callable thunk (a capturing one is refused with a diagnostic), and #346 adds C structs with function
> fields. The text below is the original finding. Remaining work: MIDI input through a callback on the
> real EF44, and the native window.


`EnumWindows(callback, 0)` compiles but **crashes at run time**, for a capturing lambda and for a
capture-free one alike. The cause is in the toolchain, not the probe:

- `selfhost/codegen/src/eir/model.ens` defines a function value as *"a zeroed closure object whose
  first word is the code pointer"*, and a call through one as *"the target is the code pointer the
  closure object leads with"*.
- `selfhost/codegen/src/emit/foreign.ens` (`marshalled`) passes a function argument to a foreign call
  **unchanged** — the closure object's pointer, not a bare code pointer.

So a C function that calls the value jumps to the closure object (data), not code. It works only for
the compiler's own bridges (`ens_thread_start`, …), which are emitted with the closure convention.
`spec.md:2146` says a parameter of an external function that takes a function value has a `shared`
function type *"because the library may call the function"*, so the intent is there, but nothing in
the tree exercises a real DLL callback and nothing reports it as unsupported.

**This blocks two requirements** as written today:

- **MIDI input.** WinMM input is callback- or buffer-driven. The buffer route needs a `MIDIHDR` whose
  `lpData` is a pointer to a data buffer, and Ens has no way to take a pointer to a `byte[]`, so it
  is not expressible either.
- **A native UI.** Any real Win32 window needs a `WndProc`, i.e. a function pointer.

### Ways through (need your call)

- **(a) Fix it in Ens** — pass a callable address for function arguments, or diagnose the case as
  unsupported. Then MIDI input and a native window are both plain Ens.
- **(b) Tiny C shim** (MSVC 14.51 is installed here) — a small `midi_bridge.dll` that opens the WinMM
  input with a proper C callback and exposes `poll(byte[] out)`; bound through `native` + the local
  DLL. One process, one extra small artifact, no language change.
- **(c) Helper process** — a small `midi-in.exe` that prints one line per MIDI message; the Ens
  program `process.spawn`s it and reads lines. Works today with zero language changes.
- **(d) HID** — the EF44 also exposes a HID interface (`USB\VID_303A&PID_8123&MI_04`, collections
  keyboard + mouse + game controller) and a serial port (`MI_00`, COM5). Reading HID input reports
  with `ReadFile` needs no callback; it needs an experiment (turn a control while reading) to confirm
  the control data actually arrives there.

## Proposed architecture (pure Ens where possible)

```
src/
  main.ens        entry: load config, wire the parts, run the loop
  config.ens      JSON settings (ports, topics, client id, mappings), read/written by the UI
  midi.ens        pure MIDI encoding + decoding (done, tested)
  winmm.ens       MIDI out (and in, once input is solved)
  discord.ens     Discord IPC: handshake, SET_VOICE_SETTINGS, VOICE_SETTINGS_UPDATE
  mqtt.ens        MQTT 3.1.1 client over ws2_32 + Home Assistant discovery
  ha.ens          discovery payloads, one encoder -> one sensor
  deck.ens        EF44 control -> action mapping, LED state
  ui.ens          native config window (or the fallback below)
  pipe.ens        kernel32 named-pipe read/write (Discord IPC transport)
tools/            autostart + shim build scripts
tests/            ens test
```

Runtime shape: one process, a small number of tasks (MIDI read, Discord pipe, MQTT socket, UI).
No service — Discord IPC lives in the user's session, so **start at logon** is the right hook
(Task Scheduler, per-user, hidden, restart-on-failure), not a Windows service.

## Phases

1. **Skeleton + transport** (mostly done) — package, probes, MIDI out, pipe, socket, tests.
2. **Resolve the callback decision** (a/b/c/d) so MIDI input and the window are unblocked.
3. **MIDI in → actions**: decode encoder turns (relative) and encoder-push buttons; LED feedback.
4. **Discord**: IPC handshake, mute/deafen toggle on button, subscribe to voice settings, mirror
   mute/deafen (and optionally speaking) on the LEDs.
5. **Brightness**: a control that scales the LED intensity (mechanism depends on the device profile —
   see the open questions).
6. **MQTT / Home Assistant**: connect, publish discovery for one encoder as a sensor, publish values.
7. **Config UI**: edit settings, apply live, write `config.json`.
8. **Autostart + packaging**: scheduled task registration, README, drop `--verbose` logs to a file.

## Decisions I have taken (say if you disagree)

- Autostart = per-user Task Scheduler entry at logon, hidden, restart on failure. Not a service,
  because Discord IPC is per-session.
- Config as a JSON file beside the executable, rewritten atomically.
- Logging to a small rolling file under `%LOCALAPPDATA%\deck-controller\`, off by default.
- Links `winmm`, `ws2_32`, `user32` (and `kernel32`, `shell32` by default) — all part of the OS.

## Resolved decisions

- **LED messages are SysEx**, not three-byte CC. I first wrote that SysEx was out of reach because
  the `MIDIHDR` needs an `lpData` pointer; that was wrong. Declaring the pointer-bearing parameters
  as `long` and taking the buffer from `malloc` works: the address is an integer, it is packed into
  the header's first eight bytes, and the header `byte[]` is passed as its data pointer. Probed
  end to end on the EF44's output port — prepare, send and unprepare all return 0. So one SysEx
  message can carry full RGB **and** intensity for many elements at once.
- **The LEDs are taken over from the host**, via a Grid Editor profile (shipped in this repo) that
  turns off auto-intensity on every element and handles incoming MIDI (`midirx_cb` / `sysexrx_cb`)
  to set each LED. The host keeps the LED state, so "blank everything" and "restore" are two
  messages — no fader has to move to bring an LED back.
- **Home Assistant entities**: faders → `number`; encoders → `number` over a host-side running
  total; buttons → `event`; brightness → `number` (or `light`). All grouped under one device via
  `device.identifiers`, published as retained discovery payloads under the configured prefix
  (default `homeassistant`).
- **Config** is JSON in the roaming application-data folder (`%APPDATA%\deck-controller\config.json`);
  `init-config` writes every key with the secrets empty for the user to fill in.
- **Autostart** is a per-user scheduled task at logon — confirmed.
- **Discord IPC** runs under a supervisor that re-opens the pipe with backoff and re-subscribes, so
  a Discord restart or update recovers on its own.

## The Grid Editor profile

No Lua is needed. The per-element MIDI block alone is enough for the host to drive that element's
LED, once four things are right. All of this was established by experiment against the panel, not
from documentation:

- **"Sync LED intensity" must be enabled per element *and per layer*.** An encoder's LED is the
  **Encoder** layer (2); a fader's is the button/potmeter layer (1). Enabling it for the wrong layer
  does nothing, silently — which is why the faders answered and the encoders did not.
- **"Update intensity automatically" must be off** for the layer the host owns, or the element
  re-asserts its own intensity from its value and the LED snaps back within a frame.
- **The Simple Color gradient needs a colour stop at the low end.** With a single stop, low
  intensities resolve to black, so the LED looks dead until the value crosses the stop. This
  presents exactly as "it only works after turning the knob once".
- **The final colour is a mix of both layers**, so a red layer 1 tints a blue layer 2. Set the other
  layer's intensity to 0 when only one should show.

Controllers are auto-numbered on channel 0: System 31, encoders 32–35, faders 36–39, so
`element = controller - 32`.

Brightness over CC is the MIDI range (0–127), while `led_value` takes 0–255, so the host's 100% is
about half the panel's maximum unless the profile doubles it.

## Discord: working

The whole path is proved against the live client:

```
handshake -> READY
AUTHORIZE -> a code
the HTTPS exchange returned an access token of 57 characters
cached it in discord.accessToken, so this happens only once
AUTHENTICATE -> accepted
GET_VOICE_SETTINGS -> the full settings, including "deaf": false, "mute": false
SET_VOICE_SETTINGS -> accepted
SUBSCRIBE VOICE_SETTINGS_UPDATE -> accepted
```

The exchange is genuinely required: the `AUTHORIZE` code is not a token (`AUTHENTICATE` refuses it
with `4009`), so it is traded at `https://discord.com/api/oauth2/token` with the application's client
secret. `src/http.ens` does that over WinINet, and the token is cached in `discord.accessToken` so
consent and the exchange happen once rather than at every start.

What is left for Discord is application code, not protocol. A toggle that is *not* idempotent has
deliberately not been exercised: flipping the live client's mute was not something to do unannounced.

### Token lifetime and renewal

The exchange response carries `token_type`, `access_token`, `expires_in`, `refresh_token` and
`scope`. `expires_in` is **604800 seconds — seven days** — and a refresh token comes back with it.

So an expired access token does **not** need consent again. `discord.refresh` trades the refresh
token for a new access token at the same endpoint with `grant_type=refresh_token`, and the refresh
token rotates on each use, so the new one is stored. Verified end to end: `discord-renew` renewed
without `AUTHORIZE`, and the renewed token was accepted by `AUTHENTICATE` and `GET_VOICE_SETTINGS`.

`discord-connect` picks the cheapest path automatically: cached access token, else refresh, else a
full `AUTHORIZE`. A fresh consent is only needed if the refresh token is itself revoked — for
instance by removing the app's access in Discord's settings — or if it expires.

## Open questions

- The callback blocker (#327): fix in Ens (then MIDI input and the native window are plain Ens), or
  route around it. Alex is working on the Ens side.
- The native settings window is confirmed as the UI; it waits on the callback fix.

