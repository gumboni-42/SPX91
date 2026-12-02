cmake_minimum_required(VERSION 3.22)

project(SPX91 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment version")
endif()

# Locate JUCE (supports passing -DSPX91_JUCE_DIR=... or reusing local dev checkouts)
set(SPX91_JUCE_DIR "" CACHE PATH "Path to local JUCE directory")
if(NOT SPX91_JUCE_DIR)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
        set(SPX91_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE")
    elseif(EXISTS "/Users/matt/dev/Lexy224/third_party/JUCE/CMakeLists.txt")
        set(SPX91_JUCE_DIR "/Users/matt/dev/Lexy224/third_party/JUCE")
    elseif(EXISTS "/Users/matt/dev/CS-83/build/_deps/juce-src/CMakeLists.txt")
        set(SPX91_JUCE_DIR "/Users/matt/dev/CS-83/build/_deps/juce-src")
    else()
        message(FATAL_ERROR "JUCE not found. Pass -DSPX91_JUCE_DIR=/path/to/JUCE")
    endif()
endif()

add_subdirectory("${SPX91_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)

# Pure C++20 DSP static library (shared between plugin and headless verification CLI)
add_library(SPX91Dsp STATIC
    src/dsp/Spx91Programs.h
    src/dsp/Spx91Primitives.h
    src/dsp/Spx91Engine.h
    src/dsp/Spx91Engine.cpp
)

target_include_directories(SPX91Dsp PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_options(SPX91Dsp PRIVATE
    $<$<CXX_COMPILER_ID:AppleClang,Clang,GNU>:-Wall -Wextra -Wpedantic -Wno-unused-parameter>
)

# Audio Plugin (AU, VST3, Standalone)
juce_add_plugin(SPX91
    COMPANY_NAME "SPXAudio"
    BUNDLE_ID "com.spxaudio.spx91"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE SpxA
    PLUGIN_CODE Sx91
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "SPX91"
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Modulation Reverb
)

target_sources(SPX91 PRIVATE
    src/PluginProcessor.h
    src/PluginProcessor.cpp
    src/ui/Spx91Displays.h
    src/ui/Spx91LookAndFeel.h
    src/ui/PluginEditor.h
    src/ui/PluginEditor.cpp
)

target_include_directories(SPX91 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(SPX91 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(SPX91
    PRIVATE
        SPX91Dsp
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Headless DSP verification & measurement CLI
add_executable(spx91_verify
    tests/VerifyDsp.cpp
)

target_link_libraries(spx91_verify PRIVATE SPX91Dsp)
