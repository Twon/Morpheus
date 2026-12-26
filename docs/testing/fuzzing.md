# Fuzz Testing

Morpheus integrates coverage-guided fuzz testing using **LLVM libFuzzer** alongside **AddressSanitizer (ASan)** and **UndefinedBehaviorSanitizer (UBSan)**, paired with a deterministic **corpus-replay** mode that runs on every supported compiler and operating system.

## How Fuzzing Works in Morpheus

Coverage-guided fuzzing automatically generates and mutates inputs to explore new execution paths in a library. Each fuzz target exposes a standard libFuzzer entry point:

```cpp
extern "C" int LLVMFuzzerTestOneInput(std::uint8_t const* data, std::size_t size);
```

Morpheus builds every fuzz target in one of two modes depending on the `ENABLE_FUZZING` CMake option:

### Live Fuzzing Mode (`ENABLE_FUZZING=ON`)

- Requires **LLVM Clang** with the libFuzzer runtime (`libclang_rt.fuzzer`).
- `cmake/fuzzing.cmake` verifies compiler and linker support at configure time via `try_compile` and instruments all non-fuzz Morpheus targets with `-fsanitize=fuzzer-no-link`.
- On Debian/Ubuntu (`apt.llvm.org`), `libclang_rt.fuzzer` is built against `libstdc++` (`std::__cxx11::*`) while Morpheus links Clang builds with `-stdlib=libc++`. `cmake/fuzzing.cmake` handles this automatically by using `mold` (or `lld`) and linking `libstdc++.so.6` by full path (bypassing Clang's `-lstdc++` interception under `-stdlib=libc++`).
- Each fuzz executable is compiled and linked with `-fsanitize=fuzzer`, which provides `main()` and the coverage-guided mutation engine.
- Sanitizer default options and suppressions (`cmake/sanitizers/lsan.supp`, `cmake/sanitizers/tsan.supp`, and UBSan `print_stacktrace=1:halt_on_error=1`) are embedded via `libraries/core/testing/morpheus/fuzzing/sanitizer_options.cpp.in`.
- CTest registers a short, time-bounded smoke test (default `5s`, configurable via `MAX_TOTAL_TIME`) labelled `FUZZ`. To keep the source tree clean, libFuzzer writes newly discovered inputs into a scratch directory under `${CMAKE_CURRENT_BINARY_DIR}/fuzz_corpus/<target>` while reading the checked-in `CORPUS_DIR` as a read-only seed directory.

### Corpus-Replay Mode (`ENABLE_FUZZING=OFF`, default)

- Works on **every** supported toolchain (GCC, MSVC, Apple Clang, and LLVM Clang) whenever `BUILD_TESTING=ON`.
- Instead of linking libFuzzer, `morpheus_add_fuzz_test` links a lightweight standalone runner generated from `libraries/core/testing/morpheus/fuzzing/replay_main.cpp.in`.
- The runner recursively loads every file in the target's `CORPUS_DIR` (in deterministic sorted order) and passes each buffer to `LLVMFuzzerTestOneInput`.
- CTest registers the target with both `FUZZ` and `FUZZ_REPLAY` labels.

Corpus-replay serves three purposes:

1. **Permanent regression testing**: When fuzzing discovers a crash, fixing the bug and committing the minimized reproducer into `corpus/<target>/` ensures that exact input is tested on every build.
2. **Cross-platform coverage**: GCC, MSVC, and Apple Clang do not ship `libclang_rt.fuzzer`, but corpus-replay still executes all fuzz harnesses and regression inputs on Windows, macOS, and Linux.
3. **Preventing harness bit-rot**: Refactoring library APIs immediately flags broken fuzz harnesses during regular local builds instead of only in the dedicated Clang fuzzing CI job.

## Library Layout and Current Fuzz Targets

Each library places its fuzz targets, seed corpora, and optional dictionaries in a `fuzz/` subdirectory alongside `lib/` and `tests/`:

```text
libraries/
  core/
    fuzz/
      CMakeLists.txt
      serialisation_json_reader.fuzz.cpp
      serialisation_binary_reader.fuzz.cpp
      conversion_chrono.fuzz.cpp
      corpus/
        serialisation_json_reader/
        serialisation_binary_reader/
        conversion_chrono/
      dicts/
        json.dict
  application/
    fuzz/
      CMakeLists.txt
      version_scan.fuzz.cpp
      po_options.fuzz.cpp
      corpus/
        version_scan/
        po_options/
```

`libraries/core/CMakeLists.txt` and `libraries/application/CMakeLists.txt` include `fuzz/` whenever `BUILD_TESTING OR ENABLE_FUZZING` is enabled.

### Active Targets

| Target | Library | Surface Exercised | Seed Corpus / Dictionary |
| --- | --- | --- | --- |
| `MorpheusCoreSerialisationJsonFuzz` | `morpheus::core` | `JsonReader` + `JsonReadSerialiser` (`validate=true/false`, structured records, vectors, base64 byte blobs, primitives) | `corpus/serialisation_json_reader/`, `dicts/json.dict` |
| `MorpheusCoreSerialisationBinaryFuzz` | `morpheus::core` | `BinaryReader` + `BinaryReadSerialiser` (primitives, `std::optional`, `std::string`, `std::vector<std::byte>`) | `corpus/serialisation_binary_reader/` |
| `MorpheusCoreConversionChronoFuzz` | `morpheus::core` | `morpheus::conversion::fromString` across `std::chrono::duration` units (`ns` through `y`) | `corpus/conversion_chrono/` |
| `MorpheusApplicationVersionFuzz` | `morpheus::application` | `conf::scan::scan<Version>` and round-trip `conf::fmt::format` | `corpus/version_scan/` |
| `MorpheusApplicationPoFuzz` | `morpheus::application` | `morpheus::application::po::parseProgramOptions` with null-delimited synthetic `argv` tokens | `corpus/po_options/` |

## CMake Helper Reference

Fuzz targets are declared using `morpheus_add_fuzz_test` (defined in `cmake/morpheus_add_fuzz_test.cmake`):

```cmake
morpheus_add_fuzz_test(
    NAME MorpheusCoreExampleFuzz
    FOLDER "Libraries/Core/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/example"
    DICT "${CMAKE_CURRENT_SOURCE_DIR}/dicts/example.dict"
    MAX_TOTAL_TIME 10
    LABELS CORE
)

target_sources(MorpheusCoreExampleFuzz
    PRIVATE
        example.fuzz.cpp
)

target_link_libraries(MorpheusCoreExampleFuzz
    PRIVATE
        morpheus::core
)
```

Parameters:

- `NAME` *(required)*: Executable target and CTest name.
- `ALIAS` *(optional)*: Alias target name.
- `FOLDER` *(optional)*: IDE folder grouping (e.g., `"Libraries/Core/Fuzz"`).
- `CORPUS_DIR` *(optional)*: Directory containing seed and regression inputs. Passed as a read-only seed directory in live mode and replayed deterministically in replay mode.
- `DICT` *(optional)*: Path to a libFuzzer token dictionary file (used in live mode).
- `MAX_TOTAL_TIME` *(optional, default `5`)*: Smoke-run duration in seconds when invoked through CTest with `ENABLE_FUZZING=ON`.
- `LABELS` *(optional)*: Additional CTest labels appended alongside `FUZZ` (and `FUZZ_REPLAY` when `ENABLE_FUZZING=OFF`).

## Writing a New Fuzz Target

1. **Create the harness** under `libraries/<lib>/fuzz/<name>.fuzz.cpp`:
   - Keep `LLVMFuzzerTestOneInput` fast, stateless, and deterministic.
   - Catch *expected* parse or validation exceptions (for example, `JsonException`, `BinaryException`, or `boost::program_options::error`) so libFuzzer focuses on real bugs: memory corruption, undefined behaviour, assertion failures, uncaught exceptions, OOMs, and infinite loops.
   - Avoid modifying global state or writing to the filesystem.
   - For structured multi-field inputs (such as round-trip serialisation checks), use `<fuzzer/FuzzedDataProvider.h>` when `MORPHEUS_FUZZING_ENABLED` is defined, or split the raw byte buffer directly.
2. **Add seed inputs** under `libraries/<lib>/fuzz/corpus/<name>/`:
   - Include a few small representative valid and edge-case files (typically a few bytes to a few hundred bytes each).
   - Optionally add a libFuzzer `.dict` file with format keywords/tokens to help the fuzzer reach deeper parser states quickly.
3. **Register the target** in `libraries/<lib>/fuzz/CMakeLists.txt` using `morpheus_add_fuzz_test(...)`.
4. **Add the target to CI** in `.github/workflows/fuzzing.yml` so it is built and fuzzed automatically on PRs and nightly runs.

## Running Fuzz Targets Locally

### Corpus Replay (All Compilers)

With any standard preset where `BUILD_TESTING=ON`:

```bash
cmake --preset conan-debug
cmake --build --preset conan-debug
ctest --preset conan-debug -L FUZZ_REPLAY --output-on-failure
```

### Live Fuzzing with LLVM Clang

Configure with LLVM Clang and enable fuzzing together with ASan and UBSan:

```bash
cmake --preset <clang-preset> \
    -DENABLE_FUZZING=ON \
    -DENABLE_ADDRESS_SANITIZER=ON \
    -DENABLE_UNDEFINED_BEHAVIOUR_SANITIZER=ON

cmake --build --preset <clang-preset> --target MorpheusCoreSerialisationJsonFuzz
```

> **macOS note:** Apple Clang does not include `libclang_rt.fuzzer`. To run live libFuzzer locally on macOS, configure with Homebrew LLVM (`-DCMAKE_C_COMPILER=/opt/homebrew/opt/llvm/bin/clang -DCMAKE_CXX_COMPILER=/opt/homebrew/opt/llvm/bin/clang++`). Corpus-replay works out of the box with Apple Clang.

Run a fuzzer directly from the selected preset's build directory with a writable working corpus directory followed by the checked-in seed directory (single-config presets in `CMakePresets.json` emit binaries under `build/<clang-preset>/build/bin/`, whereas multi-config Conan presets emit them under `build/bin/<Config>/`):

```bash
FUZZ_BIN="build/<clang-preset>/build/bin/MorpheusCoreSerialisationJsonFuzz"
mkdir -p /tmp/morpheus_json_corpus
"${FUZZ_BIN}" \
    -max_total_time=60 \
    -dict=libraries/core/fuzz/dicts/json.dict \
    /tmp/morpheus_json_corpus \
    libraries/core/fuzz/corpus/serialisation_json_reader
```

### Reproducing and Minimizing Crashes

When libFuzzer finds a failure, it writes an artifact file such as `crash-<hash>`, `oom-<hash>`, or `timeout-<hash>`:

```bash
# Reproduce a crash deterministically
"${FUZZ_BIN}" crash-<hash>

# Shrink the reproducer to the smallest input that still triggers the bug
"${FUZZ_BIN}" \
    -minimize_crash=1 -max_total_time=30 crash-<hash>

# Merge and minimize a working corpus back into the checked-in seed directory
"${FUZZ_BIN}" \
    -merge=1 \
    libraries/core/fuzz/corpus/serialisation_json_reader \
    /tmp/morpheus_json_corpus
```

Once the bug is fixed, copy the minimized crash file into `libraries/<lib>/fuzz/corpus/<target>/` so corpus-replay guards against regressions permanently.

## Continuous Integration

Fuzzing is automated via `.github/workflows/fuzzing.yml` and invoked from `.github/workflows/ci.yml`:

- **Toolchain**: `Ubuntu Clang-22 + libc++` with `-DENABLE_FUZZING=ON -DENABLE_ADDRESS_SANITIZER=ON -DENABLE_UNDEFINED_BEHAVIOUR_SANITIZER=ON`.
- **Pull requests & pushes**: Runs each target for **30 seconds** as a fast smoke test.
- **Nightly schedule** (`02:00 UTC`): Runs each target for **300 seconds** (5 minutes) and persists discovered corpora across runs via `actions/cache` (using a unique per-run primary key with a shared `restore-keys` prefix so consecutive runs accumulate new corpus entries).
- **Failure artifacts**: If any target crashes, times out, or hits an OOM, the reproducer files are uploaded under the `fuzz-crash-artifacts` workflow artifact for local debugging.
