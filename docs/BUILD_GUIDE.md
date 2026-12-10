# Build guide

## Requirements

* A C++20 compiler. Verified with GCC 11.4 (`g++ --version`).
* CMake 3.20 or newer. Verified with 3.22.1.
* `make` (or any CMake generator).
* Python 3, standard library only, for `tools/verify_midi.py` (optional).

No dependencies are downloaded. There is no network step in configure or build.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
cd build && ctest --output-on-failure
```

The test binary can also be run directly, with an optional suite prefix:

```sh
./build/genesis_tests              # everything
./build/genesis_tests scheduler    # one suite
./build/genesis_tests milestone    # the acceptance path
```

## Options

| Option | Default | Meaning |
| --- | --- | --- |
| `GENESIS_WERROR` | `ON` | Treat warnings as errors (`-Wall -Wextra -Wpedantic -Wshadow`). |
| `GENESIS_SANITIZE` | `OFF` | Build with `-fsanitize=address,undefined`. |

Sanitizer build:

```sh
cmake -S . -B build-asan -DGENESIS_SANITIZE=ON
cmake --build build-asan -j
ASAN_OPTIONS=detect_leaks=1 ./build-asan/genesis_tests
```

## Demo

```sh
./build/genesis_demo --seed 20261210 --key C --scale natural_minor \
    --bpm 124 --bars 8 --out /tmp/out
python3 tools/verify_midi.py /tmp/out/genesis-demo.mid /tmp/out/genesis-demo.project.json
```

`--key` accepts `C`, `F#`, `Bb`, ... (a pitch class with an octave is also
accepted: `C4`). `--scale` accepts any name or alias from the theory catalogue
(`natural_minor`, `minor`, `dorian`, `harmonic_minor`, `minor_pentatonic`, ...).

## Regenerating golden files

`tests/golden/writer-golden.mid` pins the exact bytes the MIDI writer produces.
Regenerate it only for an intentional change to the file format:

```sh
./build/genesis_make_golden tests/golden/writer-golden.mid
```

## Notes on platforms

Everything here is platform-neutral C++20 plus CMake. It has been built and
tested only on Linux x86_64. macOS and Windows builds are expected to work but
are **untested** and are not claimed to work.
