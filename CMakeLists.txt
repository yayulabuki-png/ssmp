cmake_minimum_required(VERSION 3.20)
project(PianoSSM VERSION 0.1.0 LANGUAGES CXX)
if(MSVC)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ---- core engine (shared by Standalone and VST3) ------------------------------------------------
add_library(pssm_core STATIC
  src/core/cpu_features.cpp
  src/core/ssm_model.cpp
  src/core/ssm_kernel_scalar.cpp
  src/core/ssm_kernel_avx2.cpp
  src/core/ssm_net.cpp
  src/core/midi_state.cpp
  src/core/hybrid.cpp
  src/core/synth.cpp)
target_include_directories(pssm_core PUBLIC src/core)

# Only the SIMD translation unit is compiled for AVX2/FMA3. Never -march=native / global /arch:AVX2:
# the build machine and the user's CPU differ, and the runtime CPUID check selects the kernel.
if(MSVC)
  set_source_files_properties(src/core/ssm_kernel_avx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
  target_compile_options(pssm_core PRIVATE /W4 /fp:precise)
else()
  set_source_files_properties(src/core/ssm_kernel_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma")
  target_compile_options(pssm_core PRIVATE -Wall -Wextra -ffp-contract=off)
endif()

# ---- tests --------------------------------------------------------------------------------------
option(PSSM_BUILD_TESTS "Build engine tests" ON)
if(PSSM_BUILD_TESTS)
  add_executable(pssm_tests tests/test_main.cpp)
  target_link_libraries(pssm_tests PRIVATE pssm_core)
  enable_testing()
  add_test(NAME engine COMMAND pssm_tests --models ${CMAKE_BINARY_DIR}/models)
endif()

# ---- JUCE Standalone + VST3 (both link the same pssm_core engine) --------------------------------------
option(PSSM_BUILD_PLUGIN "Build the JUCE Standalone and VST3 targets" OFF)
if(PSSM_BUILD_PLUGIN)
  include(FetchContent)
  FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)

  juce_add_plugin(PianoSynth
    PRODUCT_NAME "PianoSynth"
    COMPANY_NAME "yayulabuki"
    PLUGIN_MANUFACTURER_CODE Yylb
    PLUGIN_CODE Pssm
    FORMATS Standalone VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE
    BUNDLE_ID com.yayulabuki.pianosynth)

  target_sources(PianoSynth PRIVATE
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp)
  target_include_directories(PianoSynth PRIVATE src/core src/plugin)
  target_compile_definitions(PianoSynth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)
  target_link_libraries(PianoSynth PRIVATE
    pssm_core
    juce::juce_audio_utils
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

  # Headless smoke test of the exact same processor code (no GUI shown)
  juce_add_console_app(PianoSmoke PRODUCT_NAME "PianoSmoke")
  target_sources(PianoSmoke PRIVATE
    tests/plugin_smoke.cpp
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp)
  target_include_directories(PianoSmoke PRIVATE src/core src/plugin)
  target_compile_definitions(PianoSmoke PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=0)
  target_link_libraries(PianoSmoke PRIVATE
    pssm_core juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags)
endif()
