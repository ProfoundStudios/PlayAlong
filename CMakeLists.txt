cmake_minimum_required(VERSION 3.22)

# Windows: link the C++ runtime statically, so the plugin loads on machines
# without the Visual C++ Redistributable installed (a DAW silently skips a
# plugin whose DLL dependencies are missing).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(PlayAlong VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
endif()

# JUCE: pass -DJUCE_DIR=/path/to/JUCE, or let CMake download it.
set(JUCE_DIR "" CACHE PATH "Path to a JUCE checkout")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---- Theory, chords, improviser and preview sounds (no JUCE) -----------------
add_library(PlayAlongCore STATIC
    Source/core/Theory.cpp
    Source/core/Chords.cpp
    Source/core/Improviser.cpp
    Source/core/PianoSynth.cpp
    Source/core/Synths.cpp)
target_include_directories(PlayAlongCore PUBLIC Source/core)
set_target_properties(PlayAlongCore PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- Plugin ------------------------------------------------------------------
juce_add_plugin(PlayAlong
    COMPANY_NAME "FL Tools"
    BUNDLE_ID "com.fltools.playalong"
    PLUGIN_MANUFACTURER_CODE Fltl
    PLUGIN_CODE PlAl
    FORMATS VST3 Standalone
    PRODUCT_NAME "PlayAlong"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Generator)

target_sources(PlayAlong PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(PlayAlong PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)

target_link_libraries(PlayAlong
    PRIVATE
        PlayAlongCore
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Tests -------------------------------------------------------------------
enable_testing()
add_executable(PlayAlongCoreTests tests/core_tests.cpp)
target_link_libraries(PlayAlongCoreTests PRIVATE PlayAlongCore)
add_test(NAME core COMMAND PlayAlongCoreTests)

option(PA_HOST_TEST "Build the VST3 host test and the in-process workflow test" ON)
if(PA_HOST_TEST)
    # Loads the built VST3 like a DAW: scan, parameters, editor, playback, state.
    juce_add_console_app(PlayAlongHostTest PRODUCT_NAME "PlayAlongHostTest")
    target_sources(PlayAlongHostTest PRIVATE tests/host_test.cpp)
    target_compile_definitions(PlayAlongHostTest PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(PlayAlongHostTest PRIVATE
        juce::juce_audio_processors juce::juce_gui_basics
        juce::juce_recommended_config_flags)
    add_dependencies(PlayAlongHostTest PlayAlong_VST3)

    # Drives the processor and editor in-process: type chords, pick
    # instruments, new ideas, play in sync, export MIDI, import, save/reload.
    juce_add_console_app(PlayAlongWorkflowTest PRODUCT_NAME "PlayAlongWorkflowTest")
    target_sources(PlayAlongWorkflowTest PRIVATE tests/workflow_test.cpp)
    target_include_directories(PlayAlongWorkflowTest PRIVATE $<TARGET_PROPERTY:PlayAlong,INCLUDE_DIRECTORIES>)
    target_compile_definitions(PlayAlongWorkflowTest PRIVATE $<TARGET_PROPERTY:PlayAlong,COMPILE_DEFINITIONS>)
    target_link_libraries(PlayAlongWorkflowTest PRIVATE PlayAlong)
endif()
