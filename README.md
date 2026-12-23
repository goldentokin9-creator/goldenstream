# GoldenStream 1.2 — Windows voice processor

GoldenStream is a native JUCE desktop application project for Windows 11. It is designed for this signal path:

**Shure SM7dB → Focusrite Scarlett 2i2 4th Gen → GoldenStream → virtual audio cable → Discord / games**

## Current source features

- Native Windows audio device handling through JUCE. Available device types depend on the Windows audio drivers and JUCE build configuration.
- Audio device selection, sample-rate and buffer configuration.
- Built-in high-pass filter, expander/gate, compressor, high-frequency de-esser, saturation/warmth, input/output trim and sample-peak ceiling.
- Live input/output peak meters and animated spectrum display.
- VST3 discovery and loading from common system and per-user VST3 folders.
- Save/load of built-in settings to `Documents\GoldenStream.preset`.
- Output is muted on first launch until you open **AUDIO DEVICES**, so the default mic and speakers cannot feed back.
- Statically linked runtime: the EXE runs on a clean Windows 10/11 PC with no Visual C++ Redistributable.
- Dark graphite UI with metallic-gold accents.
- GitHub Actions workflow for producing a Windows x64 Release executable on a Windows runner.

## Build on Windows 11

Requirements:

- Windows 10/11 x64
- Visual Studio 2022 with **Desktop development with C++**
- CMake 3.22 or newer
- Internet access on first configure/build to fetch JUCE 8.0.10, or a local JUCE checkout

### Standard build

1. Extract this folder.
2. Run `build_windows.bat`.
3. The builder verifies the expected executable at `build\GoldenStream_artefacts\Release\GoldenStream.exe` and copies it to `dist\GoldenStream.exe` for easy launching.

### Offline / local JUCE build

Set `JUCE_DIR` to a JUCE source checkout containing `CMakeLists.txt`, then run `build_windows.bat`. Example:

`set JUCE_DIR=C:\Libraries\JUCE`

### Build through GitHub Actions

Push the project to a GitHub repository and run the **Windows 11 build** workflow from the Actions tab (or push to `main` / `master`). The workflow compiles on a Windows Server 2022 runner and publishes both the executable and a ZIP package as downloadable build artifacts.

## Audio routing

Windows does not allow an ordinary desktop app to replace the microphone endpoint system-wide. To send processed audio to Discord and games, install a virtual audio cable (for example VB-Audio Virtual Cable), then:

1. Connect the SM7dB to Scarlett input 1 with XLR.
2. Enable 48 V phantom power on the Scarlett. The SM7dB's built-in preamp requires phantom power. Start with its +18 dB setting if needed and set Scarlett gain so loud speech peaks around -12 to -6 dBFS.
3. In GoldenStream, select the Scarlett input and the virtual cable playback endpoint as output.
4. In Discord, select the virtual cable recording endpoint as the microphone.
5. Use headphones to prevent speaker bleed. Start with a 128- or 256-sample buffer; increase it if clicks/dropouts occur. If the Focusrite driver appears in GoldenStream’s device-type list, select it; otherwise use the available Windows audio device type. The available driver modes depend on the installed driver and build.

## Plug-in format notes

- **VST3:** hosting is enabled in this project.
- **VST2:** not enabled; support requires the separately licensed legacy SDK and integration.
- **AAX:** not included; it requires the Avid AAX SDK and developer program.

## Important validation status

This archive contains source code and build automation, **not a precompiled or hardware-verified EXE**. Version 1.2 fixes a compile error in 1.1 (the plug-in scratch buffer was used but never declared). It has still not been compiled against JUCE or run on Windows, because the environment that prepared it has no network access and no Windows toolchain. Your first build is the first real compile, so expect to paste back any compiler message you see.

Before relying on GoldenStream live, validate the Scarlett driver, input/output routing, buffer stability, VST3 plug-in compatibility and end-to-end latency on the target PC.

## DSP notes

The current ceiling is a sample-peak clamp, not a standards-certified true-peak limiter. The de-esser is a conservative single-band detector. These controls are intended as practical voice-cleanup tools and should be tuned by listening; avoid aggressive gating or saturation.
