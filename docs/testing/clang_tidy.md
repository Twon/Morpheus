# Static Analysis with Clang-Tidy

Morpheus uses **Clang-Tidy** for static analysis across library, test, example, and fuzzing targets. Configuration lives in [`.clang-tidy`](../../.clang-tidy), CMake integration is provided by [`cmake/modules/FindClangTidy.cmake`](../../cmake/modules/FindClangTidy.cmake), and CI automation runs in [`.github/workflows/clang-tidy.yml`](../../.github/workflows/clang-tidy.yml).

## Check Configuration

`.clang-tidy` enables `*` as a baseline and selectively disables checks that are either not applicable to Morpheus or disproportionately expensive:

- **Disabled expensive suites**: `-clang-analyzer-*` disables the path-sensitive Clang Static Analyzer. In local benchmarks, `clang-analyzer-*` accounts for 50%–87% of per-file wall time without adding diagnostics beyond the regular Clang-Tidy checks.
- **Disabled irrelevant platform and framework suites**: `-abseil-*`, `-altera-*`, `-android-*`, `-darwin-*`, `-fuchsia-*`, `-google-upgrade-googletest-case`, `-linuxkernel-*`, `-llvm-*`, `-llvmlibc-*`, `-mpi-*`, `-objc-*`, `-openmp-*`, and `-zircon-*`.
- **Header filtering**: `HeaderFilterRegex: '^libraries/.*/morpheus/.*'` with `SystemHeaders: false` restricts reported diagnostics to Morpheus headers while suppressing third-party dependency noise.

## Running Clang-Tidy Locally

### Via CMake (`CLANG_TIDY_ENABLE`)

Enable Clang-Tidy at CMake configure time to run it alongside compilation via `CMAKE_CXX_CLANG_TIDY`:

```bash
cmake --preset conan-debug -DCLANG_TIDY_ENABLE=ON
cmake --build --preset conan-debug
```

On macOS, `FindClangTidy.cmake` automatically locates Homebrew's LLVM `clang-tidy` (`brew --prefix llvm`) and passes `-nostdinc++ -isystem <macOS SDK>/usr/include/c++/v1` so Clang-Tidy resolves the Apple Clang libc++ headers consistently.

### CMake Options

| Option | Default | Description |
| --- | --- | --- |
| `CLANG_TIDY_ENABLE` | `OFF` | Enable `CMAKE_CXX_CLANG_TIDY` using `.clang-tidy`. |
| `CLANG_TIDY_CACHE_ENABLE` | `ON` | Create a CMake-managed Python virtual environment (`${CMAKE_BINARY_DIR}/clang_tidy_venv`) from `cmake/requirements/clang_tidy_requirements.txt` and wrap `clang-tidy` with `clang-tidy-cache` (`ctcache`). |

## Caching Results with `clang-tidy-cache` (`ctcache`)

When both `CLANG_TIDY_ENABLE=ON` and `CLANG_TIDY_CACHE_ENABLE=ON` are set, `FindClangTidy.cmake` uses `virtualenv_create(IMMEDIATE ...)` (from `cmake/virtualenv.cmake`) to create `${CMAKE_BINARY_DIR}/clang_tidy_venv` and install `ctcache` from [`cmake/requirements/clang_tidy_requirements.txt`](../../cmake/requirements/clang_tidy_requirements.txt) automatically at configure time (reconfigure is a no-op unless the requirements file hash changes).

Much like `ccache` for compilation, `ctcache` hashes the preprocessed translation unit, compiler flags, and `.clang-tidy` configuration and replays cached results on subsequent runs.

### Local Persistence

No manual `pip` installation is required. By default, `ctcache` stores its cache in the system temporary directory (which may be cleared on reboot). Point `CTCACHE_DIR` to a persistent directory and enable output caching:

```bash
export CTCACHE_DIR="${HOME}/.cache/ctcache"
export CTCACHE_SAVE_OUTPUT=1
```

To bypass the cache wrapper (and skip creating the virtual environment), configure with `-DCLANG_TIDY_CACHE_ENABLE=OFF`.

## Profiling Slow Checks

If Clang-Tidy regresses in speed on a specific translation unit, use `--enable-check-profile` (and optionally `--store-check-profile=<dir>`) to inspect per-check wall times:

```bash
clang-tidy -p=build/Debug --config-file=.clang-tidy --enable-check-profile path/to/file.cpp
```

Note that `clang-analyzer-*` checks (if re-enabled) run in a separate Clang Static Analyzer consumer and do not appear in `--enable-check-profile` totals—compare total wall time with and without `--checks='-clang-analyzer-*'` to measure their impact.

## CI Workflow

[`.github/workflows/clang-tidy.yml`](../../.github/workflows/clang-tidy.yml) runs on Ubuntu 24.04 with Clang 19 and `libc++`, installing only the required Clang toolchain and `clang-tidy-19` package (via `.github/actions/setup-compiler` and `apt-get install --no-install-recommends`).

### Execution Modes

| Trigger | Mode | Behaviour |
| --- | --- | --- |
| `pull_request` (C/C++ files changed) | `diff` | Configures CMake with `CMAKE_EXPORT_COMPILE_COMMANDS=ON` and runs `.github/scripts/clang_tidy_diff.py` in parallel on changed `.cpp` files and any translation units that transitively `#include` changed headers. |
| `pull_request` (no C/C++ files changed) | `skip` | Exits immediately after scope detection without installing Clang or restoring Conan caches. |
| `pull_request` (`.clang-tidy`, `FindClangTidy.cmake`, or workflow changed) | `full` | Falls back to a full CMake build with `-DCLANG_TIDY_ENABLE=1`. |
| `push` to `main` | `full` | Full CMake build with `-DCLANG_TIDY_ENABLE=1`. |
| Nightly `schedule` | `full` | Full CMake build with `-DCLANG_TIDY_ENABLE=1`. |
| Manual `workflow_dispatch` | `full` | Full CMake build with `-DCLANG_TIDY_ENABLE=1`. |

### CI Caching

Both `full` and `diff` runs let CMake provision `ctcache` inside `${CMAKE_BINARY_DIR}/clang_tidy_venv`, set `CTCACHE_DIR=${{ runner.temp }}/ctcache` and `CTCACHE_SAVE_OUTPUT=1`, and persist the cache via `actions/cache` keyed on the runner OS, architecture, compiler version, C++ standard, standard library, and `.clang-tidy` hash.
