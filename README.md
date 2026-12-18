# sikarugir-micfix

Fixes **microphone input** for Windows apps and games running in
[Sikarugir](https://github.com/Sikarugir-App/Sikarugir) wrappers that use the
**Wine 10 / Wine 11 engines** (`WS12WineSikarugir10.x`, `WS12WineSikarugir11.x`) on macOS.

Symptoms this fixes:

- Steam (Windows) → Settings → Voice → **Test microphone** stops immediately.
- Games with voice chat (for example R.E.P.O.) don't hear you.
- With `WINEDEBUG=+coreaudio`, the log shows this for every input device:
  ```
  warn:coreaudio:get_audiounit Couldn't enable I/O on input element: ffffd581
  warn:coreaudio:ca_setup_audiounit Couldn't get unit format: ffffffce
  ```

> Not affiliated with Sikarugir, Gcenx, WineHQ, CodeWeavers or Valve.
> This is a stopgap until the engines are fixed upstream.

## Install

Requirements: a Sikarugir wrapper with a Wine 10/11 engine, and macOS microphone access
for the wrapper (System Settings → Privacy & Security → Microphone).

1. Download this repository (Code → Download ZIP) and unzip it. It already contains a
   prebuilt universal `micfix.dylib` (Apple Silicon and Intel).
2. Open Terminal, type `cd ` (with a space), drag the unzipped folder into the window
   and press Enter.
3. Type `./install.sh ` (with a space), drag your wrapper from
   `~/Applications/Sikarugir/` into the window and press Enter.
4. Start the wrapper and allow microphone access if macOS asks.

To build `micfix.dylib` yourself instead, delete it and run `./build.sh` (needs the
Xcode Command Line Tools; macOS offers to install them).

If signing fails with **Permission denied**, open System Settings → Privacy & Security →
**App Management**, allow Terminal, quit and reopen Terminal, and run the script again.

### What the installer changes

- Copies `micfix.dylib` to `YourWrapper.app/Contents/Frameworks/`.
- Adds `export DYLD_INSERT_LIBRARIES=".../micfix.dylib"` to the wrapper's
  **Unix Commands** (Configure → Configuration). It keeps any commands already there.
- Sets `CFBundleExecutable` to the real launcher binary (`Sikarugir`) instead of the
  `launcher` symlink, because macOS refuses to sign a bundle whose main executable is a symlink.
- Ad-hoc signs the wrapper (`codesign --force --deep -s -`).

Remove it with `./uninstall.sh /path/to/YourWrapper.app`.

### Notes

- If you clear **Unix Commands** in Configure, or run *Update Wrapper* in Sikarugir Creator,
  run `install.sh` again.
- After you change settings in Configure, re-sign the wrapper (just run `install.sh` again).
- `micfix.dylib` is loaded into every Wine process of the wrapper, games included. It only
  touches CoreAudio AudioUnit calls, but games with anti-cheat may object to any injected
  library. Use at your own risk.
- Set `MICFIX_LOG=/path/to/micfix.log` in Unix Commands to log what it does.

## The bug

The Sikarugir Wine 10/11 engines create the AudioUnit for **capture** streams with
`kAudioUnitSubType_DefaultOutput` (`'Apple: DefaultOutputUnit'`, `auou/def /appl`).
That unit type can only play audio, so
`AudioUnitSetProperty(kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Input, 1)`
returns `kAudioUnitErr_InvalidProperty` (**-10879**), and winecoreaudio gives up.

Upstream Wine (`dlls/winecoreaudio.drv/coreaudio.c`, `get_audiounit()`) uses
`kAudioUnitSubType_HALOutput` (`'Apple: AudioDeviceOutput'`, `auou/ahal/appl`), which can
record. The CrossOver-based engine (`WS12WineCX24.x`) also records fine.

How it was narrowed down:

| Test | EnableIO on input |
|---|---|
| Standalone program, native arm64 | 0 (OK) |
| Standalone program, x86_64 under Rosetta | 0 (OK) |
| Same, with the wrapper's environment variables | 0 (OK) |
| Fresh HALOutput unit created inside Wine's Steam.exe process | 0 (OK) |
| Wine's own capture unit inside the same process | **-10879** |

So macOS permissions, Rosetta and the environment are fine. Only the unit type that Wine
creates is wrong.

## How the fix works

`micfix.dylib` is injected with `DYLD_INSERT_LIBRARIES` and uses dyld interposing on the
AudioUnit API. When Wine tries to enable input on a `DefaultOutput` unit, micfix creates a
`HALOutput` unit and redirects every later call made on Wine's unit handle to it:
`AudioUnitSetProperty`, `AudioUnitGetProperty`, `AudioUnitInitialize`,
`AudioUnitUninitialize`, `AudioOutputUnitStart`, `AudioOutputUnitStop`, `AudioUnitRender`
and `AudioComponentInstanceDispose`. Playback units are left alone.

The proper fix belongs in the engine: use `kAudioUnitSubType_HALOutput` in
`get_audiounit()` when `dataflow == eCapture`.

## Build from source

```
./build.sh
```

Needs the Xcode Command Line Tools and produces a universal `micfix.dylib`.

## License

MIT. See [LICENSE](LICENSE). micfix contains no code from Wine, Sikarugir or
CodeWeavers. It is an independent library that uses Apple's public CoreAudio API.
