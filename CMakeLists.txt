cmake_minimum_required(VERSION 3.22)
project(Spaceweave VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Use local JUCE submodule if present; otherwise fetch JUCE 8.0.4 automatically
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# Bundle all 10 2D architectural cutaway images into BinaryData
file(GLOB CUTAWAY_IMAGES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/cutaways/cutaway_*.jpg"
)

if(NOT CUTAWAY_IMAGES)
    message(FATAL_ERROR "No cutaway images found in assets/cutaways/. Expected cutaway_01_*.jpg through cutaway_10_*.jpg.")
endif()

juce_add_binary_data(SpaceweaveAssets
    SOURCES
        ${CUTAWAY_IMAGES}
)

if(APPLE)
    set(SPACEWEAVE_FORMATS VST3 AU Standalone)
else()
    set(SPACEWEAVE_FORMATS VST3 Standalone)
endif()

juce_add_plugin(Spaceweave
    COMPANY_NAME "Spaceweave Audio"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Spwv
    PLUGIN_CODE Spw1
    FORMATS ${SPACEWEAVE_FORMATS}
    PRODUCT_NAME "SPACEWEAVE"
)

target_sources(Spaceweave
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/DspChain.h
        Source/RealtimeFilters.h
        Source/ModulatedFdnHall.h
        Source/StageRoomEngine.h
        Source/TimelineCurveEngine.h
)

target_compile_definitions(Spaceweave
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(Spaceweave
    PRIVATE
        SpaceweaveAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Standalone C++17 DSP Unit Test Suite (runs without JUCE/GUI overhead)
enable_testing()
add_executable(SpaceweaveDspTests Tests/DspUnitTests.cpp)
target_include_directories(SpaceweaveDspTests PRIVATE Source)
add_test(NAME SpaceweaveDspTests COMMAND SpaceweaveDspTests)
