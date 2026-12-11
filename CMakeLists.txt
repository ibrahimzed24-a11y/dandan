cmake_minimum_required(VERSION 3.20)
project(genesis LANGUAGES CXX VERSION 0.1.0)

# GENESIS core engine. Headless: no UI, no framework, no audio device.
# The standalone app and the plugin shells will be clients of this library.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(GENESIS_WERROR "Treat compiler warnings as errors" ON)
option(GENESIS_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

set(GENESIS_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor)
if(GENESIS_WERROR)
    list(APPEND GENESIS_WARNINGS -Werror)
endif()

add_library(genesis_core STATIC
    engine/core/src/rng.cpp
    engine/music_theory/src/pitch.cpp
    engine/music_theory/src/scale.cpp
    engine/music_theory/src/chord.cpp
    engine/music_theory/src/key.cpp
    engine/music_theory/src/voice_leading.cpp
    engine/pattern/src/pattern.cpp
    engine/midi/src/sequence.cpp
    engine/midi/src/scheduler.cpp
    engine/midi/src/writer.cpp
    engine/midi/src/tempo_map.cpp
    engine/melody/src/melody.cpp
    engine/harmony/src/harmony.cpp
    engine/rhythm/src/rhythm.cpp
    engine/arpeggiator/src/arpeggiator.cpp
    engine/bassline/src/bassline.cpp
    engine/intelligence/src/intelligence.cpp
    engine/intelligence/src/context.cpp
    engine/evolution/src/evolution.cpp
    engine/modulation/src/modulation.cpp
    engine/instrument/src/synth.cpp
    engine/sampler/src/sampler.cpp
    engine/midi_input/src/normalizer.cpp
    engine/mixer/src/mixer.cpp
    engine/mixer/src/processor.cpp
    engine/mixer/src/automation.cpp
    engine/mixer/src/level_match.cpp
    engine/plugins/src/descriptor.cpp
    engine/profiles/src/profiles.cpp
    engine/drums/src/drums.cpp
    engine/drums/src/kit.cpp
    engine/groove/src/groove.cpp
    engine/arrangement/src/arrangement.cpp
    engine/dsp/src/biquad.cpp
    engine/dsp/src/dynamics.cpp
    engine/dsp/src/delay.cpp
    engine/dsp/src/effects.cpp
    engine/dsp/src/chain.cpp
    engine/dsp/src/loudness.cpp
    engine/dsp/src/true_peak.cpp
    engine/oscillator/src/wavetable.cpp
    engine/oscillator/src/oscillator.cpp
    engine/voice/src/envelope.cpp
    engine/voice/src/filter.cpp
    engine/voice/src/mod_matrix.cpp
    engine/voice/src/voice.cpp
    engine/voice/src/polyphony.cpp
    engine/voice/src/preset.cpp
    engine/voice/src/render.cpp
    engine/project/src/json.cpp
    engine/project/src/session.cpp
    engine/project/src/effect_state.cpp
    engine/project/src/voice_state.cpp
    engine/project/src/project.cpp
)

target_include_directories(genesis_core PUBLIC
    engine/core/include
    engine/music_theory/include
    engine/pattern/include
    engine/midi/include
    engine/melody/include
    engine/harmony/include
    engine/rhythm/include
    engine/arpeggiator/include
    engine/bassline/include
    engine/intelligence/include
    engine/evolution/include
    engine/modulation/include
    engine/instrument/include
    engine/sampler/include
    engine/midi_input/include
    engine/mixer/include
    engine/plugins/include
    engine/profiles/include
    engine/drums/include
    engine/groove/include
    engine/arrangement/include
    engine/dsp/include
    engine/oscillator/include
    engine/voice/include
    engine/project/include
)

target_compile_options(genesis_core PUBLIC ${GENESIS_WARNINGS})

if(GENESIS_SANITIZE)
    target_compile_options(genesis_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(genesis_core PUBLIC -fsanitize=address,undefined)
endif()

find_package(Threads REQUIRED)

add_executable(genesis_demo apps/demo/main.cpp)
target_link_libraries(genesis_demo PRIVATE genesis_core)

add_executable(genesis_evolution apps/evolution_demo/main.cpp)
target_link_libraries(genesis_evolution PRIVATE genesis_core)

add_executable(genesis_render apps/render_demo/main.cpp apps/render_demo/export.cpp)

add_executable(genesis_osc apps/osc_demo/main.cpp)
target_link_libraries(genesis_osc PRIVATE genesis_core)

add_executable(genesis_ab apps/ab_demo/main.cpp)
target_link_libraries(genesis_ab PRIVATE genesis_core)
target_link_libraries(genesis_render PRIVATE genesis_core)

# Test sources are globbed so a new test file is picked up without editing this
# file; CONFIGURE_DEPENDS re-runs CMake when the set changes.
file(GLOB GENESIS_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/midi/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/*.cpp
)

add_executable(genesis_tests
    tests/support/harness.cpp
    tests/support/alloc_counter.cpp
    ${GENESIS_TEST_SOURCES}
)
target_include_directories(genesis_tests PRIVATE tests/support)
target_compile_definitions(genesis_tests PRIVATE GENESIS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(genesis_tests PRIVATE genesis_core Threads::Threads)

add_executable(genesis_make_golden tests/support/make_golden_main.cpp)
target_include_directories(genesis_make_golden PRIVATE tests/support)
target_link_libraries(genesis_make_golden PRIVATE genesis_core)

enable_testing()
add_test(NAME all COMMAND genesis_tests)
foreach(suite rng theory pattern json project sequence scheduler writer rt tempo_map generators rhythm arpeggiator bassline engines intelligence evolution modulation instrument sampler midi_input mixer plugins profiles session drums groove dsp oscillator voice filter mod_matrix voice_engine polyphony presets voice_render arpeggiator_steps arrangement kit ab milestone level_match musical_context quality)
    add_test(NAME ${suite} COMMAND genesis_tests ${suite})
endforeach()
