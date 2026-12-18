cmake_minimum_required(VERSION 3.22)
project(TubeStack VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

option(TS_COPY_AFTER_BUILD "Install plugins to the system plugin folders after building" ON)

set(TS_FORMATS Standalone VST3)
if(APPLE)
    list(APPEND TS_FORMATS AU)
endif()

juce_add_plugin(TubeStack
    COMPANY_NAME "TubeStackAudio"
    PLUGIN_MANUFACTURER_CODE Tsta
    PLUGIN_CODE Tbs1
    FORMATS ${TS_FORMATS}
    PRODUCT_NAME "TubeStack"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD ${TS_COPY_AFTER_BUILD}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "TubeStack needs audio input to process your instrument."
    BUNDLE_ID com.tubestackaudio.tubestack
    VST3_CATEGORIES Fx Distortion)

target_sources(TubeStack PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(TubeStack PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(TubeStack
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
