cmake_minimum_required(VERSION 3.22)
project(ElectribeX VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: use a local checkout with -DESX_JUCE_PATH=/path/to/JUCE, otherwise fetch it.
set(ESX_JUCE_PATH "" CACHE PATH "Path to a local JUCE checkout")
option(ESX_BUILD_TESTS "Build the offline render test (console app)" OFF)
option(ESX_TEST_EDITOR "Also compile the editor into the test app (enables --snapshot)" OFF)

if(ESX_JUCE_PATH)
    add_subdirectory(${ESX_JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.8
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(ESX_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND ESX_FORMATS AU)
endif()

set(ESX_CORE_SOURCES
    Source/SampleBank.cpp
    Source/PluginProcessor.cpp)

juce_add_plugin(ElectribeX
    COMPANY_NAME "01Huntrax1"
    PRODUCT_NAME "Electribe X"
    PLUGIN_MANUFACTURER_CODE Hntx
    PLUGIN_CODE Esx1
    FORMATS ${ESX_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(ElectribeX PRIVATE ${ESX_CORE_SOURCES} Source/PluginEditor.cpp)

target_compile_definitions(ElectribeX PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ElectribeX
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_lto_flags)

if(ESX_BUILD_TESTS)
    juce_add_console_app(ESXRenderTest PRODUCT_NAME "ESXRenderTest")
    target_sources(ESXRenderTest PRIVATE tests/RenderTest.cpp ${ESX_CORE_SOURCES})
    if(ESX_TEST_EDITOR)
        target_sources(ESXRenderTest PRIVATE Source/PluginEditor.cpp)
        target_compile_definitions(ESXRenderTest PRIVATE ESX_TEST_EDITOR=1)
    else()
        target_compile_definitions(ESXRenderTest PRIVATE ESX_NO_EDITOR=1)
    endif()
    target_compile_definitions(ESXRenderTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(ESXRenderTest PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags)
endif()
