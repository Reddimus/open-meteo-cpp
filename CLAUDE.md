# Development

Run `make build`, `make test`, and `make lint`. Use `make format` before
committing. `make debug` uses build-debug; sanitizers require
`-DOPEN_METEO_ENABLE_SANITIZERS=ON`. `make consumers` checks installation
and FetchContent; `python3 tools/test_install_hooks.py` protects custom hooks.

C++23, namespace open_meteo, tabs, 100 columns. Prefer explicit local types;
iterators, structured bindings, and lambda closures are exceptions.

Layers: core (errors/retry/rate limiting), HTTP (libcurl), models (private
Glaze 9), API client. The umbrella target is open_meteo::open_meteo.

Use src/json.hpp options for bounded complete JSON reads. Preserve dynamic
variable keys and null-to-NaN array positions. Current scalar values become
one-element arrays. Every retry must acquire a token. HTTP clients and API
clients need external synchronization; the token bucket is thread-safe.

Coverage is 12 core API families, not the whole upstream product. See README
for compiler/dependency floors and examples. CI builds and tests Linux,
macOS, and Windows. Releases follow the version in CMakeLists.txt.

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
