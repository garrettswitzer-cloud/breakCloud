cmake_minimum_required(VERSION 3.22)
project(breakCloud VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout:   cmake -B build -DBREAKCLOUD_JUCE_DIR=C:/dev/JUCE
# Or let CMake download JUCE:  cmake -B build
set(BREAKCLOUD_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")

if(BREAKCLOUD_JUCE_DIR)
    add_subdirectory(${BREAKCLOUD_JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(breakCloud
    COMPANY_NAME "breakCloud"
    PLUGIN_MANUFACTURER_CODE Bkcd
    PLUGIN_CODE Bkcl
    PRODUCT_NAME "breakCloud"
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Sampler)

target_sources(breakCloud PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/engine/BreakEngine.cpp
    Source/engine/SampleAnalysis.cpp)

target_include_directories(breakCloud PRIVATE Source)

target_compile_definitions(breakCloud PUBLIC
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(breakCloud
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Headless engine test:  cmake -B build -DBREAKCLOUD_TESTS=ON  then run breakCloudTest
option(BREAKCLOUD_TESTS "Build the headless engine test" OFF)
if(BREAKCLOUD_TESTS)
    juce_add_console_app(breakCloudTest PRODUCT_NAME "breakCloudTest")
    target_sources(breakCloudTest PRIVATE tests/EngineTest.cpp tests/SensitivityTest.cpp tests/LoadingTest.cpp tests/RoutingTest.cpp tests/PlayTest.cpp
        Source/PluginProcessor.cpp Source/PluginEditor.cpp
        Source/engine/BreakEngine.cpp Source/engine/SampleAnalysis.cpp)
    target_include_directories(breakCloudTest PRIVATE Source)
    target_compile_definitions(breakCloudTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
    target_link_libraries(breakCloudTest PRIVATE juce::juce_audio_utils juce::juce_dsp
                          juce::juce_recommended_config_flags)
endif()
