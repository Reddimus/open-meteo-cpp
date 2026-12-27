# Contributing

Welcome! Contributions, bug reports, and documentation improvements are appreciated.

## Prerequisites

- C++23 compiler (GCC 13+, Clang 18+ libc++, Clang 19+ libstdc++, AppleClang 16+, or MSVC 19.44+)
- CMake 3.31+ and Ninja (recommended)
- libcurl 7.85+ development headers (thread-safe build)
- Python 3, `clang-format` 18+, `clang-tidy` (optional), `doxygen` (optional), Node/`npx` for `markdownlint-cli2`

Glaze (`v9.1.0`), GoogleTest (`v1.18.0`), and Google Benchmark (`v1.10.0`) are fetched automatically via pinned URL + SHA256 archives.

## Windows 11 and Ubuntu on WSL

Run these commands from the repository root. Each platform needs its own build directory.

### Windows 11 or later (x64)

Install Visual Studio 2022 17.14+ with **Desktop development with C++**, Git, Python 3,
Ninja and CMake 3.31+. From Start, open **x64 Native Tools Command Prompt
for VS 2022** and run `powershell -NoProfile`. Check that `$env:VSCMD_ARG_TGT_ARCH`
prints `x64` and `cl` reports version 19.44 or newer for x64.
If `cmake --version` selects an older bundled copy, put the newer CMake
`bin` directory first on `PATH` in that shell. Set `$env:VCPKG_ROOT` to a
[bootstrapped vcpkg checkout](https://learn.microsoft.com/vcpkg/get_started/get-started).
CMake installs dependencies from `vcpkg.json` on the first configure.

```powershell
cmake -S . -B build-windows -G Ninja -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows -DOPEN_METEO_BUILD_CLI=ON
cmake --build build-windows --parallel 4
ctest --test-dir build-windows --output-on-failure --no-tests=error --parallel 4
```

### Ubuntu on WSL 2

Use Ubuntu 24.04 or 26.04 with GCC 13+ and CMake 3.31+. Clone with Linux Git
under `~/src` and run the commands in Ubuntu.
Ubuntu 24.04 ships CMake 3.28, so the commands below install a newer copy with pipx.

```bash
sudo apt update
sudo apt install build-essential git cmake ninja-build pkg-config python3 pipx \
  libcurl4-openssl-dev
. /etc/os-release
if [ "$VERSION_ID" = "24.04" ]; then
  pipx install 'cmake>=3.31'
  export PATH="$HOME/.local/bin:$PATH"
fi
cmake -S . -B build-wsl -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPEN_METEO_BUILD_CLI=ON
cmake --build build-wsl --parallel 4
ctest --test-dir build-wsl --output-on-failure --no-tests=error --parallel 4
```

## Day-to-Day Dev Loop

```sh
make format                          # Apply .clang-format rules in place
make lint                            # Check clang-format + explicit local-type audit
make lint-md                         # Check Markdown style with markdownlint-cli2
make test CMAKE_ARGS="-DOPEN_METEO_WARNINGS_AS_ERRORS=ON"
make consumers                       # Verify installed package and FetchContent builds
python3 tools/test_install_hooks.py  # Verify git hook guard
```

Install the local lint-only pre-commit hook (existing custom hooks are never overwritten):

```sh
make install-hooks
```

## Sanitizers (ASan + UBSan and TSan)

Debug builds alone do not enable sanitizers. Run ASan + UBSan with strict recovery disabled:

```sh
cmake -B build-san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DOPEN_METEO_ENABLE_SANITIZERS=ON -DOPEN_METEO_WARNINGS_AS_ERRORS=ON
cmake --build build-san -j
ASAN_OPTIONS="detect_leaks=1:strict_string_checks=1:detect_stack_use_after_return=1:check_initialization_order=1:strict_init_order=1:halt_on_error=1" \
UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1" \
  ctest --test-dir build-san --output-on-failure --no-tests=error --parallel 4
```

On Apple Silicon macOS, set `detect_leaks=0` in `ASAN_OPTIONS`.

Run ThreadSanitizer (TSan) to validate `RateLimiter` concurrency:

```sh
cmake -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DOPEN_METEO_ENABLE_THREAD_SANITIZER=ON -DOPEN_METEO_WARNINGS_AS_ERRORS=ON
cmake --build build-tsan -j
TSAN_OPTIONS="halt_on_error=1:second_deadlock_stack=1" \
  ctest --test-dir build-tsan --output-on-failure --no-tests=error --parallel 4
```

## Static Analysis (`clang-tidy`)

```sh
CXX=clang++-18 cmake -B build-tidy -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-stdlib=libc++" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build-tidy --target open_meteo_api -j
clang-tidy-18 -p build-tidy --warnings-as-errors='*' $(find src -name '*.cpp' | sort)
```

## Fuzzing (`libFuzzer`, Safe Scratch-Directory Recipe)

Fuzzing requires LLVM Clang (not AppleClang, GCC, or MSVC). Always copy the committed seed corpus into a temporary scratch directory before running mutating fuzz loops so new artifacts never pollute `tests/fuzz/corpus/`:

```sh
CXX=clang++ cmake -B build-fuzz -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DOPEN_METEO_BUILD_FUZZERS=ON -DOPEN_METEO_BUILD_TESTS=OFF -DOPEN_METEO_BUILD_EXAMPLES=OFF \
  -DOPEN_METEO_WARNINGS_AS_ERRORS=ON
cmake --build build-fuzz -j

# 1. Deterministic replay (zero mutations; -runs=0 precedes corpus globs):
./build-fuzz/tests/fuzz/fuzz_weather_response -runs=0 tests/fuzz/corpus/fuzz_weather_response/*
./build-fuzz/tests/fuzz/fuzz_error_and_models -runs=0 tests/fuzz/corpus/fuzz_error_and_models/*
./build-fuzz/tests/fuzz/fuzz_query_encoding -runs=0 tests/fuzz/corpus/fuzz_query_encoding/*

# 2. Mutating run in an isolated scratch directory:
scratch="$(mktemp -d)"
cp -R tests/fuzz/corpus/fuzz_weather_response "$scratch/corpus"
./build-fuzz/tests/fuzz/fuzz_weather_response -runs=2000 "$scratch/corpus"
rm -rf "$scratch"
```

Committed corpus files under `tests/fuzz/corpus/` are also replayed on every CTest run across exact-sized non-NUL-terminated buffers (`open_meteo_corpus_replay_test`).

## Benchmarks & API Docs

```sh
cmake -B build-bench -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DOPEN_METEO_BUILD_BENCHMARKS=ON -DOPEN_METEO_WARNINGS_AS_ERRORS=ON
cmake --build build-bench --target open_meteo_benchmarks -j
./build-bench/benchmarks/open_meteo_benchmarks --benchmark_dry_run=true

make docs   # Requires doxygen; fails on any documentation warning
```

## Code Style & Contracts

- C++23, namespace `open_meteo`, tabs (4-width), 100-column limit, `[[nodiscard]]` on fallible/query functions.
- Prefer explicit local types (`tools/cpp_auto_audit.py`). Iterators, structured bindings, and lambda closures may use `auto`.
- Avoid 6+ line duplicated blocks in `src/` and `include/`; factor shared URL serialization, request execution, and JSON decode helpers cleanly.
- Use `src/json.hpp` bounded read options. Preserve dynamic variable keys, null-to-NaN array positions, and one-element scalar current arrays.
- Every retry attempt must acquire a `RateLimiter` token.
- Expected request/parse errors use `Result<T>`; ordinary allocation failures may throw.
- Keep comments, docs, and tests concise. Update `CHANGELOG.md` for user-visible changes. Security issues follow [`SECURITY.md`](SECURITY.md).

## Releasing

See [`RELEASING.md`](RELEASING.md) for the release checklist and signed-tag workflow.

Contributions are licensed under [MIT](LICENSE.md).
