# HybridReverb2

**Version 2.5.01**

HybridReverb2 is a JUCE reverb plug-in that combines five room impulse responses with an algorithmic reverb tail. It appears as **Rebirberator 2** in the host.

## Build and test

Install CMake 3.22 or later, Ninja, and a compiler toolchain supported by JUCE. On Linux, also install the JUCE development libraries, Python 3.8+, Xvfb, and FFmpeg with `libx264`. The workflow lists the Ubuntu packages. [Test VST3 Debug](.github/workflows/test-vst3.yml)

VST3 Debug is the default build and test configuration. Run these commands from the repository root.

```sh
bash scripts/update-juce.sh
cmake --preset vst3-debug
cmake --build --preset vst3-debug
ctest --preset vst3-debug
```

The update script installs or refreshes the latest JUCE release in the sibling `../JUCE` checkout. To use a different checkout, pass `-DJUCE_DIR=/path/to/JUCE` when configuring.

On the Debian 13 cloud workspace with read-only system directories, run `bash scripts/build-linux-workspace.sh` from the repository root. The script uses the host compiler and Python, downloads and extracts the build dependencies under `build/linux-workspace/`, then builds and runs the VST3 Debug tests without sudo. [Workspace build script](scripts/build-linux-workspace.sh)

The Linux UI test captures five seconds of the editor and both output meters, sends a stereo impulse at 0:01, and records the stereo output at 48 kHz. It writes `build/vst3-debug/hybridreverb2-ui-test.mp4`, which GitHub Actions uploads as a run artifact.

The Linux Debug DSP checks drive the VST3 through its host parameters and report median audio-thread CPU time per sample and p99 callback latency as a percentage of the block deadline. Run them headlessly with `ctest --preset vst3-debug -L dsp -V`. Each knob and room-tail layout has its own CTest entry. To run one, use `ctest --preset vst3-debug -R "^vst3-dsp-bleed-delay$" -V`. Timing is report-only by default. On a dedicated runner, append an explicit p99 budget (in percent) to the test host command printed by CTest to make it a pass/fail check. The test host owns all timing code.

To run plug-in validation, install `pluginval` on your PATH or set `-DPLUGINVAL_EXECUTABLE=/path/to/pluginval` when configuring. On macOS and Windows, the VST3 test preset requires pluginval. [pluginval releases](https://github.com/Tracktion/pluginval/releases)

Use `vst3-release`, `standalone-debug`, or `standalone-release` with the same configure and build commands. Bundles are written to `build/<preset>/hybridrevjo_artefacts/<config>/`. [CMake configuration](CMakeLists.txt) · [Presets](CMakePresets.json)

## Audio Unit on macOS

Install Xcode and set up JUCE as above to build and smoke-test the Debug Audio Unit.

```sh
cmake --preset au-debug
cmake --build --preset au-debug
ctest --preset au-debug
```

Use `au-release` for a Release build. After building, you can install the Debug component in your user plug-in folder and validate it with `auval`.

```sh
cmake --install build/au-debug --component AudioUnit --prefix "$HOME/Library/Audio/Plug-Ins/Components"
auval -v aufx Hrb2 LDSP
```

GitHub Actions builds and tests the AU on macOS and uploads a universal Apple Silicon and Intel component. [Build Audio Unit](.github/workflows/build-au.yml)

## Release builds

See [CONTRIBUTING.md](CONTRIBUTING.md) for the required version bump choice before creating commits or pushing changes.

Set the release version in `hybridrev_jo.jucer` and update the version at the top of this README. CMake reads the project version for the plug-in metadata reported by the host. [Project file](hybridrev_jo.jucer)

Every branch push builds release ZIPs and uploads the successful packages as GitHub Actions artifacts. Push a matching tag such as `release-2.5.01` to publish a GitHub Release. The workflow checks that the tag, project version, and README agree, then publishes the packages that passed their checks. If all packages fail, it skips publishing.

| Format | Target |
| --- | --- |
| AU | macOS Universal (Apple Silicon and Intel) |
| VST3 | macOS Universal |
| VST3 | Linux x86-64 |
| VST3 | Windows x64 |

Run **Build Plug-in Release** manually in GitHub Actions to build the ZIPs on demand. The macOS bundles use ad hoc signatures, so Gatekeeper may require local approval. [Release workflow](.github/workflows/release.yml)

## Install and approve a macOS release build

1. Download and unzip the macOS package for your host. Copy the entire bundle into the matching folder in your home directory. Create the folder if it is missing.

   | Format | Bundle | Install folder |
   | --- | --- | --- |
   | AU (including Logic Pro) | `hybridrevjo.component` | `~/Library/Audio/Plug-Ins/Components/` |
   | VST3 | `hybridrevjo.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |

2. Open your host and rescan for plug-ins. Look for **Rebirberator 2**.
3. If macOS says it cannot verify the developer, go to **System Settings → Privacy & Security** after the blocked scan. If macOS shows **Open Anyway** for this plug-in, select it and confirm. Quit and reopen your host, then rescan. [Apple's Gatekeeper instructions](https://support.apple.com/en-us/102445)
4. If the developer-verification warning persists and **Open Anyway** is unavailable, quit the host. For a bundle you downloaded from this project's GitHub release or workflow artifacts, choose the matching path below. The command verifies the signature before clearing quarantine on that bundle. If verification fails, download a fresh copy.

   ```sh
   # VST3
   plugin="$HOME/Library/Audio/Plug-Ins/VST3/hybridrevjo.vst3"
   # For AU, use this path instead:
   # plugin="$HOME/Library/Audio/Plug-Ins/Components/hybridrevjo.component"
   codesign --verify --strict --verbose=2 "$plugin" &&
     xattr -dr com.apple.quarantine "$plugin"
   ```

   Reopen the host and rescan. For AU, run `auval -v aufx Hrb2 LDSP` in Terminal to check whether macOS can validate the component.
