cmake_minimum_required(VERSION 3.22)

project(MaladoyPrince VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Статический рантайм MSVC — плагину не нужен установленный VC++ Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
endif()

# JUCE скачивается автоматически при первой конфигурации
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

set(MP_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND MP_FORMATS AU)
endif()

juce_add_plugin(MaladoyPrince
    COMPANY_NAME                "Bobrilllo"
    COMPANY_WEBSITE             "https://github.com/bobrilllo/maladoy-plugin"
    PLUGIN_MANUFACTURER_CODE    Bobr
    PLUGIN_CODE                 MlPr
    PRODUCT_NAME                "Maladoy Prince"
    DESCRIPTION                 "Vocal chain: auto-tune, EQ, compression, saturation, doubler, delay, reverb"
    FORMATS                     ${MP_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx "Pitch Shift" Delay Reverb
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(MaladoyPrince PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_include_directories(MaladoyPrince PRIVATE Source)

target_compile_definitions(MaladoyPrince PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

# исходники содержат кириллицу (UTF-8)
if(MSVC)
    target_compile_options(MaladoyPrince PRIVATE /utf-8)
endif()

target_link_libraries(MaladoyPrince
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Оффлайн-тест DSP (без JUCE): cmake -DMP_BUILD_TESTS=ON
option(MP_BUILD_TESTS "Build offline DSP test" OFF)
if(MP_BUILD_TESTS)
    add_executable(offline_test tests/offline_test.cpp)
    target_include_directories(offline_test PRIVATE Source)
endif()
