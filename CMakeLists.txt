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
