# HybridReverb2
A Hybrid Reverberation using JUCE Framework
product as an AU/VST/AAX plugin to use within DAW

due to certificate problems, you'd have to build the plugin on your local computer. 



# Source
Built using JUCE 8.0.1 and Xcode 15.4
To build for yourself, see JUCE documentation on how to use Projucer. 

## Build with CMake

The project-root [CMakeLists.txt](CMakeLists.txt) defines the plugin targets,
resources, and tests. [CMakePresets.json](CMakePresets.json) defines AU, VST3,
and Standalone configurations. Run the commands below from the project root.

CMake uses a separate JUCE checkout at `../JUCE`. Run
[`bash scripts/update-juce.sh`](scripts/update-juce.sh) to install or refresh it to the latest GitHub
release. Set `-DJUCE_DIR=/path/to/JUCE` during configuration to use another
checkout. The build requires CMake 3.22 or later, Ninja, and a C++ compiler
supported by JUCE.

### VST3 Debug

VST3 Debug is the default build and test configuration. On Linux, install the
JUCE development dependencies for ALSA, Fontconfig, FreeType, and X11, along
with Python 3.8+, Xvfb, and FFmpeg with H.264 encoding for the UI test.

```sh
cmake --preset vst3-debug
cmake --build --preset vst3-debug
ctest --preset vst3-debug
```

On Linux, CTest runs [the UI test script](scripts/ui_test.py) in a private
virtual display and writes `build/vst3-debug/hybridreverb2-ui-test.mp4`.
The clip shows the first five seconds of the loaded VST3 editor and the left
and right output peak meters. The host sends one sample of stereo impulse at
exactly 0:01 and records the plugin's stereo output without using an audio device.
The [Test VST3 Debug workflow](.github/workflows/test-vst3.yml) uploads
the MP4 as a run artifact.

CMake also supports VST3 Release through the `vst3-release` preset. Install
pluginval on your PATH or set `-DPLUGINVAL_EXECUTABLE=/path/to/pluginval` to
add plugin validation to CTest, including on macOS and Windows.
[pluginval releases](https://github.com/Tracktion/pluginval/releases)

### Audio Unit on macOS

Install Xcode to build the AU. The AU Debug smoke test loads and initializes
the built component without installing it.

```sh
cmake --preset au-debug
cmake --build --preset au-debug
ctest --preset au-debug
```

Use the `au-release` preset for the Release component. To install the
Debug component for use in a DAW or with Apple's validator, run the following
after the build completes.

```sh
cmake --install build/au-debug --component AudioUnit --prefix "$HOME/Library/Audio/Plug-Ins/Components"
auval -v aufx Hrb2 LDSP
```

The [Build Audio Unit workflow](.github/workflows/build-au.yml) builds the AU
and Standalone on a GitHub-hosted macOS runner, tests the Debug AU, and packages
a universal Apple Silicon and Intel AU component.

### Standalone and editor tasks

Use `standalone-debug` or `standalone-release` to build the app without a DAW.

```sh
cmake --preset standalone-debug
cmake --build --preset standalone-debug
```

Cursor and VS Code share [build and test tasks](.vscode/tasks.json) and
[debugger configurations](.vscode/launch.json). Install CodeLLDB to use the
debugger configurations. On macOS, set `JUCE_AUDIO_PLUGIN_HOST` to the absolute
path of the AudioPluginHost executable before launching or attaching to it.

CMake puts bundles under `build/<preset>/hybridrevjo_artefacts/<config>/`.

### Source layout

- `Source/IR/` holds the five embedded stereo impulse responses.
- `Source/Modular/` holds the comb and all-pass filter stages.
- `Source/Utility/` holds shared modulation, matrix, prime, and spectrum code.

The release version is set in [hybridrev_jo.jucer](hybridrev_jo.jucer). CMake
reads the same version, and the plugin editor displays the generated value.



# Version 2.06
stripped unnecessary code, prefiltering button removed for further refinement (does not affect audio)


# Version 2.05
AU effect plugin
supports mono->mono, mono->stereo, stereo->stereo channel configuration
supports native arm64, intel64 buildable
2026: added ParameterManager support to initialize parameter without UI
