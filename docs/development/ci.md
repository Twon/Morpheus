# Continuous Integration and Caching

Morpheus uses GitHub Actions to run formatting checks, static analysis, sanitizers, coverage, mutation testing, documentation builds, multi-compiler CMake builds, and Conan packaging. Because the full matrix compiles C++23/C++26 dependencies across Linux, macOS, and Windows, CI relies on a tailored Conan 2 caching strategy designed to stay within GitHub Actions' **10 GB per-repository cache limit**.

## Pipeline Structure

The top-level orchestrator [`.github/workflows/ci.yml`](https://github.com/Twon/Morpheus/blob/main/.github/workflows/ci.yml) triggers on:

- Pushes to `main`
- Pull requests (with `cancel-in-progress: true` per branch)
- Daily scheduled runs (`0 2 * * *` UTC)
- Manual `workflow_dispatch`

Jobs are organised into four sequential gates so fast checks fail early before the full compiler matrix starts:

```text
Gate 1: Pre-commit  |  Integrity Checks
                         |
                         v
Gate 2: Sanitizers  |  Code Coverage  |  Mutation Testing  |  Documentation
        IWYU        |  Clang-Tidy     |  Verify Headers
                         |
                         v
Gate 3: CMake (34-job multi-compiler matrix: Release & Debug)
                         |
                         v
Gate 4: Conan Package (conan create + test_package)
```

### Workflow Overview

| Gate | Workflow | Purpose | Runner / Compilers | Conan Cache Usage |
| --- | --- | --- | --- | --- |
| 1 | `pre-commit.yml` | Runs `.pre-commit-config.yaml` hooks (formatting, lint) | `ubuntu-latest` | None |
| 1 | `integrity_checks.yml` | Repository integrity checks | `ubuntu-latest` | None |
| 2 | `sanitizers.yml` | ASan + UBSan and TSan test runs (`Debug`) | Ubuntu GCC-16, Ubuntu Clang-22 (`libc++`), macOS Apple Clang 18, Windows MSVC 2019 (ASan) | Shares base cache keys with `cmake.yml` |
| 2 | `code_coverage.yml` | Lcov/Cobertura coverage upload to Codecov (`Debug`) | `ubuntu-latest` GCC-15 | Shares base cache key with `cmake.yml` |
| 2 | `mutation_testing.yml` | Incremental Mull LLVM-IR mutation testing (`Debug`) | `ubuntu-24.04` Clang-20 (`libc++`) | Shares base cache key with `cmake.yml` |
| 2 | `documentation.yml` | Doxygen + Breathe + Sphinx build & GitHub Pages deploy (`Debug`) | `ubuntu-latest` GCC-15 | Uses `-documentation` suffix with base-key fallback |
| 2 | `iwyu.yml` | Include What You Use analysis (`Debug`) | `ubuntu-24.04` Clang-19 (`libc++`, C++23) | Shares cache key with `clang-tidy.yml` (separate from `cmake.yml`, which uses C++26) |
| 2 | `clang-tidy.yml` | Static analysis via `clang-tidy` (`Debug`) | `ubuntu-24.04` Clang-19 (`libc++`, C++23) | Shares cache key with `iwyu.yml` (separate from `cmake.yml`, which uses C++26) |
| 2 | `verify_headers.yml` | Standalone header self-containment checks (`Debug`) | Ubuntu GCC-16, Ubuntu Clang-22 (`libc++`), Ubuntu FTLC 0.5.6, macOS Apple Clang 17, Windows MSVC 2019 | Shares base cache keys with `cmake.yml` |
| 3 | `cmake.yml` | Full CMake configure, build, and CTest matrix (`Release` & `Debug`) | Ubuntu GCC 12–16, Ubuntu Clang 16–22 (`libc++`), Ubuntu FTLC 0.5.6 (core + application), Windows MSVC 2019, macOS Apple Clang 16–18 | Populates and reuses all base compiler cache keys |
| 4 | `conan.yml` | `conan create` and `test_package` verification (`Release` & `Debug`) | Ubuntu GCC-15, Ubuntu Clang-20 (`libc++`), Windows MSVC 2019, macOS Apple Clang 17 | Shares base cache keys with `cmake.yml` |

## Shared Composite Actions

Common CI setup lives under `.github/actions/` so all workflows behave consistently:

- **`setup-compiler`**: Installs the requested GCC, Clang (+ `libc++`), FTLC, MSVC MSBuild, or selects the Xcode version on macOS.
- **`setup-python`**: Installs Python 3.13 and `requirements.txt` (including Conan).
- **`setup-conan`**: Detects and configures `.conan2/profiles/default`, `.conan2/global.conf`, and exports `CONAN_CONFIGURE_PRESET` / `CONAN_BUILD_PRESET`.
- **`conan-cache-restore`**: Computes the cache key, restores `conan_cache_save.tgz` via `actions/cache/restore`, unpacks it with `conan cache restore`, and snapshots restored package references.
- **`conan-cache-save`**: On eligible `main` cache misses, filters and archives built-from-source packages via `.github/scripts/conan_cache_save.py` and uploads the archive via `actions/cache/save`.

## How Conan CI Caching Works

GitHub Actions enforces a **10 GB total cache quota per repository** with LRU eviction. With 16 compiler/OS configurations, naively caching every Debug and Release Conan directory from every branch quickly overflows 10 GB and forces repeated full rebuilds of Boost and other dependencies. Morpheus uses five layered optimisations to keep cache size small and hit rates high.

### 1. Cache Key Format and Fallback

`conan-cache-restore` builds the cache key from the `conanfile.py` hash and the normalised target profile:

```text
<hash(**/conanfile.py)>-build-<os>-<arch>-<deps_build_type>-<compiler>-<version>[-cpp<std>][-<stdlib>][-<suffix>]
```

- **`base-key`** omits `[-<suffix>]` and is passed as `restore-keys`. Workflows that need extra build tools (such as `documentation.yml`, which passes `cache-suffix: "documentation"` for `doxygen`) can therefore seed their cache from the matching compiler's base cache instead of rebuilding Boost and all runtime dependencies from scratch.
- Workflows reuse the same cached binaries whenever **all** key inputs match (OS, architecture, dependency build type, compiler, version, C++ standard, and stdlib). In practice, `sanitizers.yml`, `code_coverage.yml`, `mutation_testing.yml`, `verify_headers.yml`, and `conan.yml` share base cache keys directly with `cmake.yml`, while `iwyu.yml` and `clang-tidy.yml` share a Clang-19 / C++23 cache with each other (distinct from `cmake.yml`'s Clang-19 / C++26 entry).

### 2. Sharing Release Dependencies for Debug Builds on Linux and macOS

Debug builds of third-party libraries (especially Boost, Catch2, GTest, and SDL) are significantly larger than Release builds due to debug symbols.

- On **Linux and macOS**, `setup-conan` configures `Debug` jobs with `build_type=Release` globally for dependencies and overrides only Morpheus itself:

  ```ini
  [settings]
  build_type=Release
  &:build_type=Debug
  morpheus/*:build_type=Debug
  ```

  Morpheus (and `test_package` during `conan create`) still compiles in `Debug` with full debug symbols, sanitizers, coverage, or Mull instrumentation, while `conan-cache-restore` maps `deps_build_type` to `Release`. This cuts the number of Linux/macOS cache entries in **half**.
- On **Windows**, `Debug` and `Release` keep separate dependency builds and cache keys to maintain MSVC C runtime (CRT) compatibility.

### 3. Read-Only Pull Requests and `main`-Only Writes

GitHub Actions caches are branch-scoped, so writing caches on every PR branch duplicates entries and evicts `main`'s baseline caches.

- `conan-cache-restore` uses **`actions/cache/restore`** on all events (PRs automatically read from `main`'s cache via GitHub's default-branch fallback).
- `conan-cache-save` runs and invokes **`actions/cache/save`** only when **all** of the following hold:
  - `env.CONAN_CACHE_HIT != 'true'`
  - `github.event_name != 'pull_request'`
  - `github.ref == 'refs/heads/main'`

After a `conanfile.py` change is merged to `main`, the first `main` run (or nightly scheduled run) populates the new cache entries once, and all subsequent PRs and `main` builds reuse them.

### 4. Dynamic Built-From-Source Filtering

Rather than maintaining a hardcoded list of packages to exclude, `.github/scripts/conan_cache_save.py` inspects the Conan 2 cache dynamically before archiving:

1. **Built vs. prebuilt detection**: Conan 2 stores locally built packages under `<conan_home>/p/b/<hash>/p`, whereas prebuilt binaries and header-only packages downloaded from ConanCenter live under `<conan_home>/p/<hash>/p`. Only built-from-source packages (such as Boost, Catch2, GTest, SDL, FTXUI, `mold`, `ninja`, `doxygen`) are archived; prebuilt tools like `cmake`/`b2` and header-only libraries (`vulkan-headers`, `rapidjson`, `ctre`, `magic_enum`, `unordered_dense`, etc.) are skipped and re-downloaded from ConanCenter in seconds.
2. **Retaining inherited packages across restores**: Newer Conan 2 releases (2.32+) restore archived packages into the canonical `p/<hash>/p` layout rather than `p/b/<hash>/p`. To ensure derived caches (such as `documentation` after a base-key fallback restore) do not drop inherited binaries, `conan-cache-restore` snapshots the restored package references into `conan_restored_pkglist.json` immediately after `conan cache restore` (before `conan install` downloads anything). `conan-cache-save` passes `--restored-list` to `conan_cache_save.py` so both inherited packages and newly built `p/b/` packages are retained, while `morpheus/*` and newly downloaded prebuilt/header-only packages remain excluded.
3. **Single-pass compression**: `conan cache save` is invoked with `-cc core:compresslevel=0` (uncompressed tar) so `actions/cache` performs a single compression pass (zstd/gzip) without double-compressing.
4. **Empty-archive guard**: If every dependency on a platform was satisfied by prebuilt ConanCenter binaries, `conan_cache_save.py` exits with code `2` and the upload step is skipped.

### 5. Trimmed Boost Components

In `conanfile.py`, `Morpheus.configure()` disables unused Boost compiled libraries via `without_* = True`, building only the compiled libraries Morpheus links (`log`, `test`, `program_options`, `filesystem`), their transitive dependencies (`atomic`, `chrono`, `container`, `date_time`, `exception`, `regex`, `thread`), and `serialization` (which Boost 1.91.0's `b2` builds implicitly). All Boost headers remain packaged in `Boost::headers`, so header-only usages such as `boost::stacktrace` and `boost::iostreams` continue to work without compiling or caching their `.a`/`.lib` archives or transitive compression libraries (`bzip2`, `zlib`, `zstd`, `libbacktrace`, `libiconv`).

## Testing the Cache Filter Script Locally

You can inspect what `.github/scripts/conan_cache_save.py` would archive from your local Conan 2 cache without cleaning or writing an archive:

```bash
python3 .github/scripts/conan_cache_save.py --dry-run
```

Useful options:

| Option | Default | Description |
| --- | --- | --- |
| `-o`, `--output` | `conan_cache_save.tgz` | Output tarball path. |
| `--compress-level` | `0` | Conan `core:compresslevel` setting. |
| `--exclude` | `morpheus/` | Package reference prefix to exclude (repeatable). |
| `--restored-list` | *(none)* | Optional `conan list --format=json` snapshot of restored packages to retain. |
| `--dry-run` | `false` | Print kept and skipped packages without running `conan cache clean` or writing an archive. |
