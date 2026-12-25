# Mutation Testing

Morpheus integrates LLVM IR-level mutation testing using **Mull** (`mull-ir-frontend` + `mull-runner`) to evaluate the effectiveness of Catch2 unit test suites beyond line and branch coverage.

While code coverage verifies which lines of production code are *executed* by tests, mutation testing introduces small, controlled faults ("mutants" such as changing `+` to `-` or `<` to `<=`) and verifies whether the test suite actually *fails* when behaviour changes. Every **surviving** mutant highlights either a missing assertion, an untested edge case, or redundant/equivalent logic.

## How Mutation Testing Works in Morpheus

Unlike source-to-source mutation tools that edit source files and recompile once per mutant, Mull instruments LLVM Intermediate Representation (IR) during a single Clang build and toggles individual mutants at runtime.

### 1. Compile-Time Instrumentation (`mull-ir-frontend`)

When `ENABLE_MUTATION_TESTING=ON` is configured with LLVM Clang, `cmake/mutation.cmake`:

- Auto-discovers the Mull Clang pass plugin (`mull-ir-frontend-<clang-major>`) and runner (`mull-runner`) matching the active Clang major version.
- Creates a build-only `INTERFACE` target `MutationTesting` (`mutation::mull`) with `-fpass-plugin=<plugin> -g -grecord-command-line`, linked via `$<BUILD_INTERFACE:mutation::mull>` so instrumentation flags never leak into `morpheus-export-set`.
- Instruments Morpheus library targets under `libraries/*/lib` (excluding `thirdparty`) **and** the configured test executables in `MORPHEUS_MUTATION_TEST_TARGETS`. Instrumenting the test executables ensures that **header-only templates** from `libraries/*/lib/*.hpp` instantiated inside test translation units are also mutated, while `mull.yml`'s path filters ensure test `.cpp` files themselves are skipped.
- Sets `CXX_COMPILER_LAUNCHER` (`cmake -E env MULL_CONFIG=<config>`, preserving any existing launcher such as `ccache`) on instrumented targets so locally selected configurations control compilation as well as the runner.

### 2. Runtime Execution and Per-Library Scoping (`mull-runner`)

For each test executable in `MORPHEUS_MUTATION_TEST_TARGETS`, `cmake/mutation.cmake` creates a `mutation-<TestTarget>` custom target (and an aggregate `mutation-test` target):

- `mull-runner` first executes the unmutated test binary as a baseline (failing immediately if baseline tests fail), then activates each mutant in parallel (`--workers`) and classifies it as **Killed**, **Survived**, or **Timed out**.
- **Per-library scoping**: For any test target located under `libraries/<lib>/tests`, CMake generates a runner-specific config (`<build>/mutation/mull-runner-<TestTarget>.yml`) whose `includePaths` is narrowed to `.*libraries/<lib>/lib/.*`. This prevents transitively linked libraries (tested by other suites) from leaking uncovered mutants into unrelated test binaries.
- **Incremental Git-diff mode**: When `MORPHEUS_MUTATION_GIT_DIFF_REF` is set, CMake strips any existing `gitProjectRoot` / `gitDiffRef` keys from the base config and appends YAML-escaped `gitProjectRoot` and `gitDiffRef` entries to the generated runner config so Mull only evaluates mutants on lines modified relative to that Git ref.

## Configuration (`mull.yml`)

The repository-root `mull.yml` controls default mutators, timeouts, and path filtering:

- **`timeout: 5000`**: Aborts any mutant execution exceeding 5 seconds (catching infinite loops introduced by boundary or increment mutations).
- **`mutators: [cxx_default]`**: Enables Mull's default C++ mutator group (`cxx_increment`, `cxx_arithmetic`, `cxx_comparison`, and `cxx_boundary`). Additional groups such as `cxx_logical`, `cxx_bitwise`, `cxx_assignment`, `cxx_calls`, or `cxx_all` can be enabled in `mull.yml` or via a custom `MORPHEUS_MUTATION_CONFIG`.
- **`includePaths`**: Restricts mutations to `.*libraries/.*/lib/.*` (Morpheus production library sources and public headers).
- **`excludePaths`**: Excludes `.*thirdparty.*`, `.*tests/.*`, `.*mocking/.*`, `.*testing/.*`, `.*examples/.*`, and `.*build/.*`. Mutating test code, mocks, or third-party headers does not measure library test quality and adds unnecessary runtime overhead.

## CMake Options and Targets Reference

Mutation testing is implemented in `cmake/mutation.cmake` and wired into the root `CMakeLists.txt`.

### Cache Variables

| Variable | Default | Description |
| --- | --- | --- |
| `ENABLE_MUTATION_TESTING` | `OFF` | Enables Mull instrumentation and creates `mutation-*` targets. Requires upstream LLVM Clang. |
| `MORPHEUS_MUTATION_PLUGIN` | *(auto-detected)* | Explicit path to `mull-ir-frontend-<clang-major>`. |
| `MORPHEUS_MUTATION_RUNNER` | *(auto-detected)* | Explicit path to `mull-runner`. |
| `MORPHEUS_MUTATION_CONFIG` | `${PROJECT_SOURCE_DIR}/mull.yml` | Base Mull YAML configuration file used during compilation and as the template for per-target runner configs. |
| `MORPHEUS_MUTATION_TEST_TARGETS` | `MorpheusCoreTests;MorpheusApplicationTests;MorpheusGfxTests;MorpheusVisualisationTests` | Semicolon-separated list of Catch2 test executables to run under Mull. Fails configure if none of the listed targets exist. |
| `MORPHEUS_MUTATION_REPORTERS` | `IDE;Elements` | Semicolon-separated list of Mull reporters (`IDE`, `Elements`, `SQLite`, `GitHubAnnotations`, `Patches`). |
| `MORPHEUS_MUTATION_GIT_DIFF_REF` | `""` | Optional Git ref (e.g. `origin/main` or `HEAD~1`) for incremental diff-scoped mutation testing. |
| `MORPHEUS_MUTATION_WORKERS` | `""` | Optional parallel worker count passed to `mull-runner --workers`. |

### Custom Targets

- `mutation-<TestTarget>` (e.g. `mutation-MorpheusCoreTests`): Builds `<TestTarget>` and runs `mull-runner` on it, writing reports to `<build>/mutation/`.
- `mutation-test`: Aggregate target that runs every configured `mutation-<TestTarget>` suite.

## Running Mutation Testing Locally

### 1. Install Mull Matching Your Clang Version

Mull's compiler plugin must match your LLVM/Clang major version.

**Ubuntu / Debian** (e.g. Clang 20):

```bash
curl -1sLf 'https://dl.cloudsmith.io/public/mull-project/mull-stable/setup.deb.sh' | sudo -E bash
sudo apt-get update
sudo apt-get install -y mull mull-20
```

**macOS (Homebrew)** (requires upstream Homebrew LLVM, not Apple Clang):

```bash
brew install llvm@20 mull-project/mull/mull@20
```

> **macOS note:** Apple Clang does not support loading upstream LLVM pass plugins. Configure with Homebrew LLVM (`-DCMAKE_C_COMPILER=/opt/homebrew/opt/llvm@20/bin/clang -DCMAKE_CXX_COMPILER=/opt/homebrew/opt/llvm@20/bin/clang++`).

### 2. Configure and Run

Run all default suites:

```bash
cmake --preset <clang-preset> -DENABLE_MUTATION_TESTING=ON
cmake --build --preset <clang-preset> --target mutation-test
```

Run a single library's suite:

```bash
cmake --build --preset <clang-preset> --target mutation-MorpheusCoreTests
```

Run incrementally against changes relative to `origin/main` (recommended during local development):

```bash
cmake --preset <clang-preset> \
    -DENABLE_MUTATION_TESTING=ON \
    -DMORPHEUS_MUTATION_GIT_DIFF_REF=origin/main \
    -DMORPHEUS_MUTATION_WORKERS=$(nproc)
cmake --build --preset <clang-preset> --target mutation-test
```

## Interpreting Results and Reporters

- **`IDE` reporter**: Prints compiler-style `file:line:col: warning: Survived: ...` diagnostics directly to the console and CI logs.
- **`Elements` reporter**: Generates Stryker Mutation Testing Elements reports under `<build>/mutation/<TestTarget>.json` (and HTML when viewed with Mutation Testing Elements), showing per-file mutation scores and surviving mutants.
- **`GitHubAnnotations` reporter**: Emits GitHub Actions `::warning` workflow commands so surviving mutants appear inline on PR diffs and in the workflow run summary.

If a surviving mutant represents an **equivalent mutant** (a syntactic change that produces identical observable behaviour, such as changing `<=` to `<` on a branch where equality is unreachable), consider whether the code can be simplified, or verify whether an additional boundary assertion would meaningfully tighten the test suite.

## Continuous Integration

Mutation testing runs in **Gate 2** of `.github/workflows/ci.yml` via `.github/workflows/mutation_testing.yml`:

- **Environment**: `ubuntu-24.04` with **Clang 20 + `libc++` + C++26** and `mull` / `mull-20` (running under `xvfb-run` so `MorpheusGfxTests` can exercise X11 platform code).
- **Scoping**:
  - On **pull requests**, `ci.yml` passes `git_diff_ref: origin/<base_ref>` for fast diff-scoped checks.
  - On **pushes to `main`**, `ci.yml` diffs against `github.event.before` (falling back to `HEAD~1`).
  - On **manual runs** (`workflow_dispatch`), you can specify a custom `git_diff_ref` (or leave it empty for a full run) and customize `test_targets`.
- **Reporting**: CI enables `-DMORPHEUS_MUTATION_REPORTERS=IDE;Elements;GitHubAnnotations` and always uploads `<build>/mutation` as the `mull-mutation-reports` workflow artifact.
