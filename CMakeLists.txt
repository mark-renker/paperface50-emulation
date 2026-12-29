cmake_minimum_required(VERSION 3.22)
project(SergePaperface50 VERSION 1.3.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
  # universal by default (release installers); -DPF_ARCHS=arm64 for a faster native-only dev build
  set(PF_ARCHS "arm64;x86_64" CACHE STRING "macOS architectures to build")
  set(CMAKE_OSX_ARCHITECTURES "${PF_ARCHS}" CACHE STRING "" FORCE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

# ---- JUCE: use a local checkout when present, otherwise fetch 8.0.6 --------
if(EXISTS "$ENV{HOME}/JUCE/CMakeLists.txt")
  message(STATUS "Using local JUCE at $ENV{HOME}/JUCE")
  add_subdirectory("$ENV{HOME}/JUCE" JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(PF_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND PF_FORMATS AU)
endif()

set(PF_SOURCES
  src/plugin/PluginProcessor.cpp)

function(pf50_common target)
  target_compile_definitions(${target} PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    PF50_VERSION_STRING="${PROJECT_VERSION}")
  target_link_libraries(${target} PRIVATE
    juce::juce_audio_utils
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
endfunction()

# ---- Instrument -------------------------------------------------------------
juce_add_plugin(Paperface50
  PRODUCT_NAME "Paperface 50"
  COMPANY_NAME "Renky Denk Audio"
  BUNDLE_ID com.blacktieventures.paperface50
  PLUGIN_MANUFACTURER_CODE Bktv
  PLUGIN_CODE Pf50
  FORMATS ${PF_FORMATS}
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Paperface50 PRIVATE ${PF_SOURCES})
target_compile_definitions(Paperface50 PRIVATE PF50_FX=0)
pf50_common(Paperface50)

# ---- FX variant -------------------------------------------------------------
juce_add_plugin(Paperface50FX
  PRODUCT_NAME "Paperface 50 FX"
  COMPANY_NAME "Renky Denk Audio"
  BUNDLE_ID com.blacktieventures.paperface50fx
  PLUGIN_MANUFACTURER_CODE Bktv
  PLUGIN_CODE Pf5F
  FORMATS ${PF_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Paperface50FX PRIVATE ${PF_SOURCES})
target_compile_definitions(Paperface50FX PRIVATE PF50_FX=1)
pf50_common(Paperface50FX)

# ---- Gauntlet DSP suite (no JUCE) ------------------------------------------
add_executable(pf50_gauntlet tests/GauntletTests.cpp)
set_target_properties(pf50_gauntlet PROPERTIES CXX_STANDARD 17)

# ---- UI snapshot tool -------------------------------------------------------
juce_add_console_app(pf50_snapshot PRODUCT_NAME "pf50_snapshot")
target_sources(pf50_snapshot PRIVATE tools/Snapshot.cpp src/plugin/PluginProcessor.cpp)
target_compile_definitions(pf50_snapshot PRIVATE PF50_FX=0 JUCE_MODAL_LOOPS_PERMITTED=1)
pf50_common(pf50_snapshot)
target_link_libraries(pf50_snapshot PRIVATE juce::juce_gui_extra)

# ---- UX suite (editor cable gestures, tooltips, state compatibility) ---------
juce_add_console_app(pf50_uxtests PRODUCT_NAME "pf50_uxtests")
target_sources(pf50_uxtests PRIVATE tests/UxTests.cpp src/plugin/PluginProcessor.cpp)
target_compile_definitions(pf50_uxtests PRIVATE PF50_FX=0 JUCE_MODAL_LOOPS_PERMITTED=1)
pf50_common(pf50_uxtests)
target_link_libraries(pf50_uxtests PRIVATE juce::juce_gui_extra)

enable_testing()
add_test(NAME gauntlet COMMAND pf50_gauntlet)
add_test(NAME uxtests COMMAND pf50_uxtests)

# ---- Measurement bench (bench/README.md) -------------------------------------
# Engine-level renderer: no JUCE; bench/run_bench.py also compiles it directly so it
# can render a git reference tree for null tests.
add_executable(pf50_bench bench/render/Bench.cpp)
target_include_directories(pf50_bench PRIVATE src/engine)
set_target_properties(pf50_bench PROPERTIES CXX_STANDARD 17)

# Plugin-level bench: drives the real PF50Processor (instrument and FX builds).
foreach(PF_BENCH_FX 0 1)
  if(PF_BENCH_FX)
    set(PF_BENCH_TARGET pf50_pluginbench_fx)
  else()
    set(PF_BENCH_TARGET pf50_pluginbench)
  endif()
  juce_add_console_app(${PF_BENCH_TARGET} PRODUCT_NAME "${PF_BENCH_TARGET}")
  target_sources(${PF_BENCH_TARGET} PRIVATE tools/PluginBench.cpp src/plugin/PluginProcessor.cpp)
  target_compile_definitions(${PF_BENCH_TARGET} PRIVATE PF50_FX=${PF_BENCH_FX} JUCE_MODAL_LOOPS_PERMITTED=1)
  pf50_common(${PF_BENCH_TARGET})
  target_link_libraries(${PF_BENCH_TARGET} PRIVATE juce::juce_gui_extra)
endforeach()
