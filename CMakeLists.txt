cmake_minimum_required(VERSION 3.22)

project(P2PMasterSend VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Runtime estático do MSVC: a DLL do plugin não depende do Visual C++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE: usa uma cópia local se JUCE_DIR for informado (-DJUCE_DIR=C:/JUCE),
# senão baixa a versão fixada abaixo.
set(JUCE_DIR "" CACHE PATH "Pasta com o código do JUCE (opcional)")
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

juce_add_plugin(P2PMasterSend
    COMPANY_NAME "P2P Call"
    COMPANY_WEBSITE "https://voz.tempsharing.com.br"
    PLUGIN_MANUFACTURER_CODE P2Pc
    PLUGIN_CODE P2Pm
    PRODUCT_NAME "P2P Master Send"
    DESCRIPTION "Envia a master do REAPER para a sala do P2P Call"
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Tools
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(P2PMasterSend PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/MasterSender.cpp
    Source/ProcessLoopback.cpp)

# Literais em UTF-8 (textos com acento; ver Source/Text.h).
target_compile_options(P2PMasterSend PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_compile_definitions(P2PMasterSend PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(P2PMasterSend
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
