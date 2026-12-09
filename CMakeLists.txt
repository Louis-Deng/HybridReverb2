cmake_minimum_required(VERSION 3.22)

# Projucer and CMake both generate the editor's ProjectInfo from this version.
set(projucer_file "${CMAKE_CURRENT_SOURCE_DIR}/hybridrev_jo.jucer")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${projucer_file}")
file(READ "${projucer_file}" projucer_xml)
string(REGEX MATCH "<JUCERPROJECT[^>]*>" projucer_project "${projucer_xml}")
if(NOT projucer_project MATCHES "[ \t\r\n]version=\"([0-9]+([.][0-9]+)+)\"")
    message(FATAL_ERROR "Could not read the project version from hybridrev_jo.jucer")
endif()
project(HybridReverb2 VERSION "${CMAKE_MATCH_1}" LANGUAGES C CXX)

get_property(is_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT is_multi_config AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build configuration" FORCE)
endif()

set(HYBRIDREVERB2_FORMATS "VST3" CACHE STRING "Formats to build (AU, VST3, Standalone)")
if(NOT HYBRIDREVERB2_FORMATS)
    message(FATAL_ERROR "Select at least one format (AU, VST3, or Standalone).")
endif()
foreach(format IN LISTS HYBRIDREVERB2_FORMATS)
    if(NOT format MATCHES "^(AU|VST3|Standalone)$")
        message(FATAL_ERROR "Unsupported format: ${format}")
    endif()
    if(format STREQUAL "AU" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        message(FATAL_ERROR "Audio Unit builds require macOS and Xcode. Use the vst3-debug or vst3-release preset on this platform.")
    endif()
endforeach()

set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" CACHE PATH "Path to the local JUCE checkout")
if(NOT EXISTS "${JUCE_DIR}/modules/juce_core/juce_core.h")
    message(FATAL_ERROR "JUCE was not found at ${JUCE_DIR}. Run scripts/update-juce.sh or set JUCE_DIR.")
endif()
add_subdirectory("${JUCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)

juce_add_plugin(hybridrevjo
    COMPANY_NAME "Louis DSP"
    COMPANY_WEBSITE "https://github.com/Louis-Deng"
    BUNDLE_ID com.LouisDSP.hybridrevjo
    PLUGIN_MANUFACTURER_CODE LDSP
    PLUGIN_CODE Hrb2
    PRODUCT_NAME hybridrevjo
    PLUGIN_NAME "Rebirberator 2"
    AU_EXPORT_PREFIX hybridrevjoAU
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Reverb Stereo
    FORMATS ${HYBRIDREVERB2_FORMATS}
)
juce_generate_juce_header(hybridrevjo)

if(TARGET hybridrevjo_AU)
    install(DIRECTORY "$<TARGET_BUNDLE_DIR:hybridrevjo_AU>" DESTINATION .
        USE_SOURCE_PERMISSIONS COMPONENT AudioUnit)
endif()

juce_add_binary_data(HybridReverb2Resources SOURCES
    Source/IR/aula.wav
    Source/IR/lecture.wav
    Source/IR/meeting.wav
    Source/IR/office.wav
    Source/IR/stair.wav
)
set_target_properties(HybridReverb2Resources PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

target_sources(hybridrevjo PRIVATE
    Source/ParameterManager.cpp
    Source/PluginEditor.cpp
    Source/PluginProcessor.cpp
)
target_compile_definitions(hybridrevjo PUBLIC
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_WEB_BROWSER=0
)
target_link_libraries(hybridrevjo PRIVATE
    HybridReverb2Resources
    juce::juce_audio_utils
    juce::juce_dsp
)

include(CTest)
if(BUILD_TESTING)
    if(TARGET hybridrevjo_AU)
        find_library(AUDIO_TOOLBOX_FRAMEWORK AudioToolbox REQUIRED)
        find_library(CORE_FOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
        add_executable(hybridrevjo_au_smoke tests/AudioUnitSmoke.cpp)
        target_compile_features(hybridrevjo_au_smoke PRIVATE cxx_std_17)
        target_link_libraries(hybridrevjo_au_smoke PRIVATE
            "${AUDIO_TOOLBOX_FRAMEWORK}" "${CORE_FOUNDATION_FRAMEWORK}")
        add_dependencies(hybridrevjo_au_smoke hybridrevjo_AU)
        add_test(NAME au-smoke COMMAND hybridrevjo_au_smoke "$<TARGET_BUNDLE_DIR:hybridrevjo_AU>")
    endif()

    if(TARGET hybridrevjo_VST3)
        get_target_property(vst3_bundle hybridrevjo_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_BUILD_TYPE STREQUAL "Debug")
            find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
            find_package(X11 REQUIRED)
            find_program(XVFB_EXECUTABLE Xvfb REQUIRED)
            find_program(FFMPEG_EXECUTABLE ffmpeg REQUIRED)

            add_executable(vst3_ui_capture tests/Vst3UiCapture.cpp tests/Vst3DspChecks.cpp)
            target_compile_definitions(vst3_ui_capture PRIVATE
                JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
            target_link_libraries(vst3_ui_capture PRIVATE
                juce::juce_audio_processors juce::juce_audio_formats X11::X11)
            add_dependencies(vst3_ui_capture hybridrevjo_VST3)
            add_test(NAME ui-test COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/ui_test.py"
                --host "$<TARGET_FILE:vst3_ui_capture>" --plugin "${vst3_bundle}"
                --output "${CMAKE_CURRENT_BINARY_DIR}/hybridreverb2-ui-test.mp4"
                --xvfb "${XVFB_EXECUTABLE}" --ffmpeg "${FFMPEG_EXECUTABLE}")
            set_tests_properties(ui-test PROPERTIES TIMEOUT 210)
            foreach(dsp_case IN ITEMS
                    defaults dry-wet-mix decay-time modulation-amount modulation-rate
                    damping matrix-rotation-speed stereo-bleed bleed-delay early-reflections-mix late-reverb-mix prefilter-state
                    room-tail-stereo room-tail-mono room-tail-mono-to-stereo surround-routing)
                add_test(NAME vst3-dsp-${dsp_case}
                    COMMAND "$<TARGET_FILE:vst3_ui_capture>" "${vst3_bundle}" --dsp-check "${dsp_case}")
                set_tests_properties(vst3-dsp-${dsp_case} PROPERTIES LABELS dsp TIMEOUT 300 RUN_SERIAL TRUE)
            endforeach()
        endif()

        find_program(PLUGINVAL_EXECUTABLE NAMES pluginval
            HINTS "/Applications/pluginval.app/Contents/MacOS")
        if(PLUGINVAL_EXECUTABLE)
            add_test(NAME vst3-pluginval COMMAND "${PLUGINVAL_EXECUTABLE}"
                --strictness-level 5 --skip-gui-tests
                --sample-rates 44100,48000 --block-sizes 128,512
                --timeout-ms 120000 --validate "${vst3_bundle}")
        else()
            message(STATUS "Install pluginval or set PLUGINVAL_EXECUTABLE to enable VST3 validation.")
        endif()
    endif()
endif()
