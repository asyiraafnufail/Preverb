cmake_minimum_required(VERSION 3.22)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(PreVerb VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(STATUS "Using local JUCE from: ${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    message(STATUS "Fetching JUCE 8.0.6 via FetchContent...")
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.6
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_binary_data(PreVerbAssets
    SOURCES
        Assets/Inter-Medium.ttf
        Assets/Inter-SemiBold.ttf
)

juce_add_plugin(PreVerb
    COMPANY_NAME "PreVerb"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Prvb
    PLUGIN_CODE Prvb
    FORMATS VST3 Standalone
    PRODUCT_NAME "PreVerb"
    VST3_CATEGORIES Fx Reverb
)

target_sources(PreVerb
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/SwellRenderer.cpp
        Source/PreVerbLookAndFeel.cpp
)

target_include_directories(PreVerb
    PRIVATE
        Source
)

target_compile_definitions(PreVerb
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(PreVerb
    PRIVATE
        PreVerbAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

juce_generate_juce_header(PreVerb)

juce_add_console_app(PreVerbTests
    PRODUCT_NAME "PreVerbTests"
)

target_sources(PreVerbTests
    PRIVATE
        Tests/PreVerbTests.cpp
        Source/SwellRenderer.cpp
)

target_include_directories(PreVerbTests
    PRIVATE
        Source
)

target_compile_definitions(PreVerbTests
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(PreVerbTests
    PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_core
        juce::juce_events
    PUBLIC
        juce::juce_recommended_config_flags
)

juce_generate_juce_header(PreVerbTests)
