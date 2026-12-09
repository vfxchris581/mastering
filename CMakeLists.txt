cmake_minimum_required(VERSION 3.22)

project(AurumMaster VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
endif()

option(AURUM_BUILD_PLUGIN "Build the JUCE VST3 plug-in and standalone application" ON)
option(AURUM_BUILD_TESTS  "Build the objective DSP test-suite" ON)
set(AURUM_JUCE_PATH "" CACHE PATH "Use a local JUCE checkout instead of downloading it")

# ---------------------------------------------------------------------------------------
# DSP core: framework-free, shared bit-for-bit by the plug-in, the standalone app and tests
# ---------------------------------------------------------------------------------------
add_library(aurum_dsp STATIC
    source/dsp/Compressor.cpp
    source/dsp/Limiter.cpp
    source/dsp/LoudnessMeter.cpp
    source/dsp/MasteringEngine.cpp
    source/dsp/Oversampler.cpp
    source/dsp/Resampler.cpp
    source/dsp/TransientEngine.cpp
    source/dsp/TruePeak.cpp)
target_include_directories(aurum_dsp PUBLIC source)
set_target_properties(aurum_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    # /fp:precise is the default; never use /fp:fast for this code (null tests rely on it)
    target_compile_options(aurum_dsp PRIVATE /W4 /wd4100 /O2)
else()
    target_compile_options(aurum_dsp PRIVATE -Wall -Wextra -Wshadow -O3 -fno-fast-math)
endif()

# ---------------------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------------------
if(AURUM_BUILD_TESTS)
    enable_testing()
    add_executable(aurum_dsp_tests tests/DspTests.cpp)
    target_link_libraries(aurum_dsp_tests PRIVATE aurum_dsp)
    if(NOT MSVC)
        target_compile_options(aurum_dsp_tests PRIVATE -O3)
    endif()
    foreach(suite loudness truepeak oversampler nulls ceiling modes punch distortion
                  compressor stereo transients dither robustness resampler)
        add_test(NAME dsp_${suite} COMMAND aurum_dsp_tests ${suite})
    endforeach()
endif()

# ---------------------------------------------------------------------------------------
# JUCE plug-in + standalone
# ---------------------------------------------------------------------------------------
if(AURUM_BUILD_PLUGIN)
    if(AURUM_JUCE_PATH)
        add_subdirectory(${AURUM_JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.4
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    juce_add_plugin(AurumMaster
        COMPANY_NAME "VFX Audio"
        COMPANY_WEBSITE "https://github.com/vfxchris581/mastering"
        BUNDLE_ID com.vfxaudio.aurummaster
        PRODUCT_NAME "AURUM Master"
        VERSION ${PROJECT_VERSION}
        PLUGIN_MANUFACTURER_CODE Vfxa
        PLUGIN_CODE Aurm
        FORMATS VST3 Standalone
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Fx Dynamics Mastering
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "AURUM Master processes audio from your audio interface inputs."
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(AurumMaster PRIVATE
        source/plugin/Parameters.cpp
        source/plugin/PluginProcessor.cpp
        source/plugin/PluginEditor.cpp
        source/plugin/PresetManager.cpp
        source/plugin/ui/AurumLookAndFeel.cpp
        source/plugin/ui/Controls.cpp
        source/plugin/ui/MeterComponents.cpp
        source/plugin/standalone/FilePlayer.cpp
        source/plugin/standalone/OfflineRenderer.cpp
        source/plugin/standalone/StandalonePanel.cpp)

    target_include_directories(AurumMaster PRIVATE source)

    target_compile_definitions(AurumMaster PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_USE_FLAC=1
        JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE=0)

    target_link_libraries(AurumMaster
        PRIVATE
            aurum_dsp
            juce::juce_audio_utils
            juce::juce_audio_formats
            juce::juce_audio_processors
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Headless GUI + offline-export check: renders the real editor (Easy/Advanced, plug-in and
    # standalone layouts) to PNG files and runs an export round trip through the file writers.
    option(AURUM_BUILD_UI_CHECK "Build the headless editor snapshot / export round-trip tool" OFF)
    if(AURUM_BUILD_UI_CHECK)
        juce_add_console_app(AurumUiCheck PRODUCT_NAME "AurumUiCheck")
        target_sources(AurumUiCheck PRIVATE
            tests/UiCheck.cpp
            source/plugin/Parameters.cpp
            source/plugin/PluginProcessor.cpp
            source/plugin/PluginEditor.cpp
            source/plugin/PresetManager.cpp
            source/plugin/ui/AurumLookAndFeel.cpp
            source/plugin/ui/Controls.cpp
            source/plugin/ui/MeterComponents.cpp
            source/plugin/standalone/FilePlayer.cpp
            source/plugin/standalone/OfflineRenderer.cpp
            source/plugin/standalone/StandalonePanel.cpp)
        target_include_directories(AurumUiCheck PRIVATE source)
        target_compile_definitions(AurumUiCheck PRIVATE
            JucePlugin_Name="AURUM Master" JucePlugin_VersionString="${PROJECT_VERSION}"
            JucePlugin_Build_Standalone=0 JUCE_MODAL_LOOPS_PERMITTED=1
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_FLAC=1)
        target_link_libraries(AurumUiCheck PRIVATE aurum_dsp juce::juce_audio_utils juce::juce_audio_formats
                              juce::juce_audio_processors juce::juce_recommended_config_flags)
    endif()
endif()
