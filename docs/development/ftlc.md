# Building with FTLC

Morpheus supports building its core and application libraries (`MorpheusCore` and `MorpheusApplication`) with [FTLC](https://github.com/rysana-os/ftlc) (*Faster Than Light Compiler*), a standalone C23/C++23 compiler with its own C and C++ runtime and standard library.

## Scope and Limitations

FTLC produces self-contained static executables and links only object files and archives that FTLC itself compiled. It does not link prebuilt `.o`, `.a`, or `.so` libraries (such as `libX11`, `libXrandr`, or `libGL`) and does not compile Objective-C++ (`OBJCXX`) or link macOS frameworks.

Because of this architecture:

- **Built targets**: `MorpheusCore`, `MorpheusApplication`, and their unit tests.
- **Disabled by default**: `MORPHEUS_BUILD_GFX` (`MorpheusGfx*`, `MorpheusVisualisation`, and `examples/gfx`), `MORPHEUS_LINK_WITH_MOLD`, and `MORPHEUS_CODE_COVERAGE` are automatically disabled when FTLC is detected.
- **Target platform**: `x86-64` Linux is FTLC's stable target and is the platform tested in Morpheus CI.

### Notable FTLC Differences

- **Predefined macros**: FTLC defines `__FTLC__`, `__FTLC_MAJOR__`, `__FTLC_MINOR__`, and `__FTLC_PATCHLEVEL__` in addition to `__GNUC__`. Morpheus detects FTLC explicitly in `morpheus/core/base/compiler.hpp` (`MORPHEUS_FTLC_COMPILER`) and in `cmake/compiler.cmake` (`MORPHEUS_COMPILER_IS_FTLC` / `MORPHEUS_COMPILER_FTLC_VERSION`) so CMake conformance checks and warning flags do not misidentify FTLC as GCC.
- **Standard library**: FTLC ships its own C++23 standard library (`<chrono>`, `<expected>`, `<format>`, `<print>`, `<mdspan>`, `<memory>` `std::out_ptr`, and `<ranges>` are provided natively; `std::indirect` / `std::polymorphic` use the `value_types` fallback, and `<stacktrace>` uses `boost::stacktrace`). `std::chrono` time zones only support UTC.
- **Sanitizers & coverage**: FTLC supports `-fsanitize=undefined` only (no ASan, TSan, or `--coverage`).

## Installing FTLC

On x86-64 Linux (requires AVX2 and BMI2):

```bash
curl -fsSL https://ftlc.sh | bash
export PATH="$HOME/.ftlc/bin:$PATH"
ftlc --version
```

To pin a specific release (e.g. `0.5.6`):

```bash
ftlc upgrade 0.5.6 --force
```

## Configuring Conan

Conan 2 does not include `ftlc` in its built-in `settings.yml`. Morpheus provides `.conan/settings_user.yml` (defining `compiler.ftlc` with `version: ["ANY"]`) and ready-to-use profiles under `.conan/profiles/ftlc/0.5/`.

Install the repository's Conan configuration (which copies both `settings_user.yml` and the profiles into `.conan2/`):

```bash
conan config install ./.conan
```

Because `compiler=ftlc` has its own Conan settings identity, FTLC builds use isolated package IDs and cache keys, never mixing prebuilt GCC/Clang binaries with FTLC archives.

## Building with Conan and CMake

Install dependencies (building from source with FTLC) and configure/build via the generated presets:

```bash
conan install ./ \
  -pr:h .conan2/profiles/ftlc/0.5/x64-release \
  -pr:b .conan2/profiles/ftlc/0.5/x64-release \
  --build missing

cmake --preset conan-release
cmake --build --preset conan-release
ctest --preset conan-release --output-on-failure
```

For debug builds, substitute `x64-debug` and `conan-debug`.

Standalone CMake presets (`ftlc-x64-debug`, `ftlc-x64-release`, `ftlc-x64-rwdi`, `ftlc-x64-msr`) are also provided in `CMakePresets.json` with `MORPHEUS_BUILD_GFX=OFF` and `MORPHEUS_LINK_WITH_MOLD=OFF`.

## CI Integration

FTLC is tested on `ubuntu-24.04` (x86-64 Linux) in:

- **CMake workflow** (`.github/workflows/cmake.yml`): `Release` and `Debug` builds and test runs for `MorpheusCore` and `MorpheusApplication`.
- **Verify Headers workflow** (`.github/workflows/verify_headers.yml`): Standalone header self-containment checks (`all_verify_interface_header_sets`).
