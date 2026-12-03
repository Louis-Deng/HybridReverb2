# HybridReverb2
A Hybrid Reverberation using JUCE Framework
product as an AU/VST/AAX plugin to use within DAW

due to certificate problems, you'd have to build the plugin on your local computer. 



# Source
Built using JUCE 8.0.1 and Xcode 15.4
To build for yourself, see JUCE documentation on how to use Projucer. 

## Build with CMake

The project-root [CMakeLists.txt](CMakeLists.txt) defines the plugin targets,
resources, and tests. [CMakePresets.json](CMakePresets.json) defines the AU and
VST3 configurations. Run the commands below from the project root.

CMake uses a separate JUCE checkout at `../JUCE`. Run
[`bash scripts/update-juce.sh`](scripts/update-juce.sh) to install or refresh it to the latest GitHub
release. Set `-DJUCE_DIR=/path/to/JUCE` during configuration to use another
checkout. The build requires CMake 3.22 or later, Ninja, and a C++ compiler
supported by JUCE.

### Audio Unit on macOS

Install Xcode. AU Debug is the default macOS build and test configuration.
The smoke test loads and initializes the built component without installing it.

```sh
cmake --preset au-debug
cmake --build --preset au-debug
ctest --preset au-debug
```

Use `cmake --preset au-release` and `cmake --build --preset au-release` for
the Release component.

The [Build Audio Unit workflow](.github/workflows/build-au.yml) runs these
presets on a GitHub-hosted macOS runner. It builds a universal Apple Silicon and
Intel component. AU Debug runs the smoke test by default. Download the
component ZIP from the workflow run's artifacts.

### VST3

Use the `vst3-debug` or `vst3-release` preset on macOS, Windows, or Linux.
On Linux, install the JUCE development dependencies for ALSA, Fontconfig,
FreeType, and the X11 headers. To validate the VST3, install
[pluginval](https://github.com/Tracktion/pluginval) on your PATH or supply its
path with `-DPLUGINVAL_EXECUTABLE=/path/to/pluginval`.

```sh
cmake --preset vst3-debug
cmake --build --preset vst3-debug
ctest --preset vst3-debug
```

Linux validation needs an X11 display. In a headless environment, use
`xvfb-run -a ctest --preset vst3-debug`.

CMake puts bundles under `build/<preset>/hybridrevjo_artefacts/<config>/`.




# Version 2.06
stripped unnecessary code, prefiltering button removed for further refinement (does not affect audio)


# Version 2.05
AU effect plugin
supports mono->mono, mono->stereo, stereo->stereo channel configuration
supports native arm64, intel64 buildable
2026: added ParameterManager support to initialize parameter without UI
