# Building AURUM Master

## Requirements

| Platform | Toolchain |
|---|---|
| macOS 12+ | Xcode 14 or newer (command line tools), CMake ≥ 3.22, optionally Ninja |
| Windows 10/11 | Visual Studio 2022 (Desktop C++), CMake ≥ 3.22 |
| Linux (development/CI) | GCC 11+ or Clang 14+, CMake, Ninja and the JUCE dependencies below |

JUCE 8.0.4 is fetched automatically by CMake (`FetchContent`). To use a local checkout instead pass
`-DAURUM_JUCE_PATH=/path/to/JUCE`.

## Commands

```bash
# configure + build (Release)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel

# objective DSP test-suite (all suites, ~5 min)
ctest --test-dir build -C Release --output-on-failure
# or run individual suites / print the full measurement report
./build/aurum_dsp_tests loudness truepeak ceiling
```

macOS universal binary:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
```

Windows (Visual Studio generator):

```bat
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Linux packages (Ubuntu/Debian):

```bash
sudo apt install ninja-build libasound2-dev libjack-jackd2-dev libfreetype6-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev \
  libglu1-mesa-dev mesa-common-dev
```

## Outputs

`build/AurumMaster_artefacts/Release/`
* `Standalone/AURUM Master.app` (macOS) / `AURUM Master.exe` (Windows)
* `VST3/AURUM Master.vst3`

## Options

| Option | Default | |
|---|---|---|
| `AURUM_BUILD_PLUGIN` | ON | JUCE plug-in + standalone |
| `AURUM_BUILD_TESTS` | ON | objective DSP tests (`aurum_dsp_tests`, registered with CTest) |
| `AURUM_BUILD_UI_CHECK` | OFF | `AurumUiCheck`: renders the editor to PNG headlessly and runs export/state/undo round trips |
| `AURUM_JUCE_PATH` | empty | use a local JUCE checkout |

## Packaging

* macOS: `installer/mac/make_dmg.sh <artefacts dir> <version> <out dir>` → DMG with an installer package and
  drag-and-drop bundles (ad-hoc signed).
* Windows: Inno Setup 6 — `ISCC /DAppVersion=1.0.0 /DBuildDir=<artefacts dir> installer\windows\AurumMaster.iss`.

Both run automatically in `.github/workflows/build.yml`. Pushing a tag `v1.2.3` creates a GitHub release with the
installers attached (update `project(... VERSION ...)` in `CMakeLists.txt` first).

## Code signing (for public distribution)

The CI produces unsigned (Windows) / ad-hoc signed (macOS) installers. For public releases:
* macOS: sign the app and VST3 with a *Developer ID Application* certificate (hardened runtime), sign the pkg
  with *Developer ID Installer*, then `xcrun notarytool submit … --wait` and `xcrun stapler staple`.
* Windows: sign `AURUM Master.exe`, the VST3 binary and the installer with an Authenticode certificate (`signtool`).
