cmake_minimum_required(VERSION 3.22)
project(LowHellR7 VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

set(R7_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND R7_FORMATS AU)
endif()

juce_add_plugin(LowHellR7
    COMPANY_NAME "Low Hell"
    PRODUCT_NAME "R-7"
    BUNDLE_ID "com.lowhell.r7"
    PLUGIN_MANUFACTURER_CODE Lowh
    PLUGIN_CODE Lr07
    FORMATS ${R7_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(LowHellR7 PRIVATE
    src/R7Circuit.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

target_compile_definitions(LowHellR7 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(LowHellR7
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Circuit-model tests against ngspice reference data (no JUCE needed)
enable_testing()
add_executable(R7CircuitTests tests/CircuitTests.cpp src/R7Circuit.cpp)
add_test(NAME circuit_vs_spice COMMAND R7CircuitTests ${CMAKE_CURRENT_SOURCE_DIR}/tests/data)

# Whole-processor test (links the plugin's shared code)
juce_add_console_app(R7ProcessorTests PRODUCT_NAME "R7ProcessorTests")
target_sources(R7ProcessorTests PRIVATE tests/ProcessorTests.cpp src/R7Circuit.cpp src/PluginProcessor.cpp src/PluginEditor.cpp)
target_compile_definitions(R7ProcessorTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(R7ProcessorTests PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
add_test(NAME processor COMMAND R7ProcessorTests)
