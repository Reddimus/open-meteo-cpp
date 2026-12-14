# Development

Run `make build`, `make test`, `make lint`, `make docs`, and `make consumers`.
Use `make format` before committing. `make debug` uses `build-debug`; sanitizers
require `-DOPEN_METEO_ENABLE_SANITIZERS=ON` (ASan+UBSan) or
`-DOPEN_METEO_ENABLE_THREAD_SANITIZER=ON` (TSan). Opt-in builds:
`-DOPEN_METEO_BUILD_BENCHMARKS=ON`, `-DOPEN_METEO_BUILD_FUZZERS=ON` (LLVM Clang
only), `-DOPEN_METEO_BUILD_CLI=ON`, `-DOPEN_METEO_WARNINGS_AS_ERRORS=ON`.
`python3 tools/test_install_hooks.py` protects custom Git hooks.

C++23, namespace `open_meteo`, tabs, 100 columns. Prefer explicit local types;
iterators, structured bindings, and lambda closures are exceptions. Keep zero
6-line duplicated blocks in `src/` and `include/`.

Layers: core (errors/retry/rate limiting), HTTP (libcurl), models (private
Glaze 9.1.0), API client. The umbrella target is `open_meteo::open_meteo`.

Use `src/json.hpp` options for bounded complete JSON reads. Preserve dynamic
variable keys, null-to-NaN array positions, `unixtime` numeric timestamps, and
multi-coordinate JSON array batches. Current scalar values become one-element
arrays. Every retry must acquire a token. HTTP clients and API clients need
external synchronization; the token bucket is thread-safe.

Coverage is 12 core API families plus Satellite Radiation, not the whole
upstream product. See `README.md` for compiler/dependency floors, examples, and
packaging manifests. CI builds and tests Linux (x86_64, ARM64, Clang 18
`clang-tidy`, Clang 19 libFuzzer replay, TSan), macOS, and Windows (vcpkg
manifest mode). Releases follow the version in `CMakeLists.txt`.

## Pre-release council

Right before creating a new release (or when running the `council` skill),
evaluate the frozen candidate against every applicable category in
[RELEASING.md](RELEASING.md) (plus newly identified categories) and benchmark it
against real-world peer weather/C++ SDKs using frozen, reproducible evidence.

- **Panel and effort:** Use two independent read-only judges—the current model
  and a model from another family (falling back to the same family one tier down
  if unavailable). Run at `medium` effort until top 2 in every applicable
  category is reached, then re-verify with both judges at `xhigh`.
- **Attribution and privacy:** Keep council briefs, evidence bundles, and
  verdicts private (outside Git). Do not add council score tables, model names,
  or tool attribution to commit messages, pull requests, or repository files
  (this overrides the `council` skill's default PR score table).
