# Changelog

All notable changes to **open-meteo-cpp** are recorded here. The format
follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and
the project uses [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.5.1] - 2026-12-26

### Fixed

- Keep only the final response body and share one timeout and decompressed
  byte limit across redirects. Once a request uses HTTPS it stays on HTTPS.
- Treat blocked redirects and malformed URLs as non-retryable. A single
  coordinate pair can use a scalar on one axis and a one-item list on the other.
- Require an explicit `http://` or `https://` scheme and validate URLs, headers, and API keys before encoding so malformed requests fail with `ErrorCode::InvalidRequest` before retries.
- Fixed `SeasonalParams` 6-hourly serialization to emit Open-Meteo's live `hourly=` wire parameter (adding `SeasonalParams::hourly` while preserving `six_hourly` as a compatibility alias) so 6-hourly seasonal requests are no longer silently ignored upstream.
- Added client-side validation in `OpenMeteoClient` for coordinate finiteness and bounds (`[-90, 90]` / `[-180, 180]`), matching `latitudes`/`longitudes` lengths, finite `tilt`/`azimuth`, and single-vs-batch method usage prior to acquiring rate-limit tokens or opening HTTP connections.
- Rejected Open-Meteo `{"error": true, "reason": "..."}` JSON error envelopes in response deserializers instead of silently returning empty zero-initialized structs.

### Documentation

- Add separate build and test instructions for native Windows 11 x64 and
  Ubuntu 24.04 or 26.04 on WSL 2 in `CONTRIBUTING.md`.

## [0.5.0] - 2026-12-14

### Added

- **Multi-coordinate batch support**: `CoordinateParams::latitudes`/`longitudes`, `deserialize_weather_responses()`, `deserialize_seasonal_responses()`, and `OpenMeteoClient::get_*_batch()` across coordinate endpoints (plus `Location::location_id`).
- **Upstream Open-Meteo `v1.31.2` parameter & schema coverage**:
  - `timeformat` (`iso8601` / `unixtime`) with exact `std::int64_t` `TimeseriesData::unix_time` decoding (both array and scalar `current` blocks).
  - `minutely_15` / `minutely_15_units` timeseries support plus `forecast_hours`, `past_hours`, `forecast_minutely_15`, `past_minutely_15`.
  - Solar radiation `tilt`/`azimuth` fields and `url::kSatelliteRadiation` (`get_satellite_radiation()`, `get_satellite_radiation_batch()`).
  - `MarineParams::models` and `LengthUnit` helper enum.
  - `AirQualityParams::domains` and `AirQualityDomain` helper enum (`auto`, `cams_europe`, `cams_global`).
  - `GeocodingParams::country_code` (wire `countryCode`) plus optional `GeocodingResult::feature_code` and `admin4`.
  - `ClimateParams::disable_bias_correction`, `FloodParams::models`, and typed enum `append_param()` overloads.
  - `OpenMeteoClient::Config::base_url_override` and `OpenMeteoClient::resolve_endpoint_url()` for self-hosted deployments and offline loopback testing.
- **Fuzzing, seed corpus & property tests**:
  - Opt-in LLVM Clang `libFuzzer` targets (`OPEN_METEO_BUILD_FUZZERS`) covering weather/seasonal/batch decoding, error/elevation/geocoding decoding, and URL query encoding.
  - Committed seed corpus (`tests/fuzz/corpus/`, `.gitattributes` `-text`) replayed deterministically in CTest across exact-sized non-NUL-terminated buffers (`open_meteo_corpus_replay_test`) and in CI Clang 19 (`-runs=0`).
  - Deterministic `SplitMix64` property-based test suite (`open_meteo_property_test`) verifying query round-trips, null-to-NaN position preservation, and `RateLimiter` token-bucket invariants.
- **Benchmarks & CLI**:
  - Opt-in Google Benchmark `v1.10.0` suite (`OPEN_METEO_BUILD_BENCHMARKS`) measuring dense JSON decode throughput and heap allocation discipline via isolated `benchmarks/alloc_counter.cpp`.
  - Opt-in `open-meteo-fetch` CLI (`OPEN_METEO_BUILD_CLI`).
- **Build hardening, static analysis & CI**:
  - `OPEN_METEO_WARNINGS_AS_ERRORS`, `OPEN_METEO_ENABLE_THREAD_SANITIZER`, hardened ASan+UBSan (`-fno-sanitize-recover=all`), and `CMAKE_CXX_SCAN_FOR_MODULES OFF`.
  - `.clang-tidy` configuration plus CI jobs for `clang-tidy` (`clang++-18 -stdlib=libc++`), `tsan`, `build-linux-clang19` libFuzzer replay, and `build-linux-arm64`.
- **Docs, visuals & packaging**:
  - Doxygen API reference (`docs/Doxyfile`, `WARN_AS_ERROR = FAIL_ON_WARNINGS`), `make docs`, and `.github/workflows/docs.yml` for GitHub Pages.
  - Architecture/rate-limit diagram (`docs/assets/architecture.svg`), VHS CLI demo (`docs/assets/demo.gif`, `docs/demo.tape`), and refreshed `README.md` / `CONTRIBUTING.md`.
  - Root `vcpkg.json` manifest (used by Windows CI in manifest mode), overlay port (`ports/open-meteo-cpp/`), registry `versions/`, and Homebrew formula (`Formula/open-meteo-cpp.rb`).

### Fixed

- Fixed `url::kMarine` from `https://api.open-meteo.com/v1/marine` (404) to `https://marine-api.open-meteo.com/v1/marine`.
- Prevented double `customer-` prefixing in `OpenMeteoClient::resolve_url()`.
- Added strict IEEE-754 bounds checks when converting JSON numeric values to `std::int64_t`.
- Honored `CLANG_FORMAT` override variable in `Makefile` `lint` and `format` targets.

### Changed

- Upgraded Glaze to `v9.1.0` and GoogleTest to `v1.18.0` via pinned URL + SHA256 archives.
- Factored shared parameter mixins, bounded JSON readers, and client request execution helpers to remove duplicated blocks across `include/` and `src/`.
- Pinned GitHub Actions workflows to full commit SHAs and switched Windows CI to vcpkg manifest mode.

## [0.4.0] - 2026-10-25

### Fixed

- Preserve current scalar weather conditions and replace reused parser outputs.
- Validate complete bounded JSON and malformed unknown fields.
- Encode query values and API keys; preserve literal string parameters.
- Bound HTTP bodies and protocols; contain C callback allocation failures.
- Normalize rate settings, honor zero waits, and pace every retry.
- Cap retry jitter and extreme duration arithmetic.
- Preserve parent build flags, portable CPUs, and custom Git hooks.

### Changed

- Require CMake 3.31 and thread-safe libcurl 7.85+; update Glaze to 9.0.0.
- Default tests, examples, and LTO to OFF in embedded builds.
- Add installed/FetchContent consumers and portable loopback HTTP tests.
- Correct setup, API coverage, error, and quota documentation.

## [0.3.0] - 2026-05-17

### Added

- `examples/example_ensemble.cpp` + `make run-ensemble` — multi-model
  ensemble reference. Plus an `EnsembleParamsTest` regression guard
  asserting `EnsembleParams` serializes a multi-model `models=` list, a
  `forecast_days>=16` horizon, and per-member
  `daily=temperature_2m_max,temperature_2m_min`. This pins the exact
  request contract that open-meteo-data's native per-member ensemble
  backend depends on (the SDK already supported it; this release makes
  it a guarded, documented, taggable boundary for consumers to pin).
- `.editorconfig` (fleet-standard: tabs, 4-width, LF, UTF-8, 100-col
  max for C++). Sibling to `.clang-format`; covers editors that don't
  read `.clang-format` (#14).
- `make pre-commit` + `make install-hooks` targets — auto-format + lint
  via git pre-commit hook (#8).

### Changed

- README install snippet pinned to v0.2.0 (#9, #10).
- README API method names: 3 wrong names corrected to match
  `client.hpp` (#11).
- CLAUDE.md endpoint list rewritten to match `include/open_meteo/client.hpp`
  — all 12 endpoints (forecast, historical, historical-forecast,
  previous-runs, ensemble, marine, air-quality, climate, seasonal,
  flood, elevation, geocoding) now listed (#12).

### Removed

- All stale `nlohmann/from_json` references from README + CLAUDE.md
  (the Glaze migration shipped in v0.2.0 made these obsolete) (#13).

## [0.2.0] - 2026-05-12

### Changed

- **BREAKING**: JSON parsing migrated from `nlohmann/json` v3.11.3 to
  [`Glaze`](https://github.com/stephenberry/glaze) v7.6.0. The public
  client API (`OpenMeteoClient::get_forecast` etc.) is unchanged.
  Internal `from_json(const nlohmann::json&, T&)` overloads have been
  replaced with `deserialize_<T>(std::string_view, T&) -> Result<void>`
  in the `open_meteo::` namespace. The transitional `json_string` /
  `json_int` / `json_double` helpers in `models/common.hpp` are gone
  (no external consumers). Benchmark: 3.4-4.0x parse speedup on a
  representative 8 KB forecast payload (nlohmann ~150 us/op → Glaze
  ~40 us/op on x86_64-v3, GCC 13.3, -O3 -DNDEBUG).
- C++23 baseline reaffirmed — Glaze requires C++23 for its
  compile-time reflection path. `CMakeLists.txt` already enforced this.

### Added

- `tests/glaze_test.cpp` — verifies parse-output shape parity with the
  pre-migration behavior (string-vs-numeric variable detection, NaN-for-
  null on numeric arrays, optional-units handling, geocoding optional
  fields, seasonal extras).
- `tests/parse_benchmark.cpp` — parse-throughput regression guard. Caps
  at 200 us/op (≈5x slower than pre-migration nlohmann baseline) with a
  30s ctest timeout.

## [0.1.3] - 2026-05-10

### Added

- Four new working examples under `examples/` — `forecast`,
  `historical`, `geocoding`, and `air_quality` — each runs against
  the live Open-Meteo endpoints and prints structured output. Gives
  consumers a one-command starting point per use case
  ([`a7e957a`](https://github.com/Reddimus/open-meteo-cpp/commit/a7e957a)).

### Fixed

- Previous-run requests for a single model now serialize the
  `model_name` query parameter — older requests dropped it on the
  single-model path, which the API silently treated as "all models"
  ([`5206446`](https://github.com/Reddimus/open-meteo-cpp/commit/5206446)).
- Examples migrated to explicit local types so `cpp_auto_audit`
  passes ([`3b48a57`](https://github.com/Reddimus/open-meteo-cpp/commit/3b48a57)).
- `cpp_auto_audit.py` now walks `--cached + --others` so new test
  files don't pass local lint and fail CI
  ([`818d4d6`](https://github.com/Reddimus/open-meteo-cpp/commit/818d4d6)).

### CI

- `build-windows` job added via vcpkg (parity with the rest of the
  SDK family).
- `release.yml` body sourced from this CHANGELOG via `--notes-file`
  so inline code spans survive
  ([`03e4f82`](https://github.com/Reddimus/open-meteo-cpp/commit/03e4f82)).
- Tag/CMakeLists `VERSION` drift caught at release time
  ([`eea9a19`](https://github.com/Reddimus/open-meteo-cpp/commit/eea9a19)).
- `actions/checkout@v6` upgrade for Node 24 runtime
  ([`1d9b88d`](https://github.com/Reddimus/open-meteo-cpp/commit/1d9b88d)).
- `MD004` (asterisk style) disabled for prose continuation parity
  ([`8ca94f5`](https://github.com/Reddimus/open-meteo-cpp/commit/8ca94f5)).

### Docs

- Add a Contributing section to the README
  ([`c404547`](https://github.com/Reddimus/open-meteo-cpp/commit/c404547)).
- Add CI / release / C++ standard / license badges to the top of the
  README ([`9e3470e`](https://github.com/Reddimus/open-meteo-cpp/commit/9e3470e)).
- Squash double-blank-line inserted by the Contributing section
  ([`776060f`](https://github.com/Reddimus/open-meteo-cpp/commit/776060f)).
- Add `CLAUDE.md` build/architecture/conventions reference
  ([`bc3a11a`](https://github.com/Reddimus/open-meteo-cpp/commit/bc3a11a)).
- Add this `CHANGELOG.md` + the auto-release-on-tag workflow it feeds
  ([`b364d25`](https://github.com/Reddimus/open-meteo-cpp/commit/b364d25)).

### Build

- Enforce explicit local cpp types
  ([`ec9716a`](https://github.com/Reddimus/open-meteo-cpp/commit/ec9716a)).

### Chore

- Production-hardening `.gitignore` patterns mirrored from the rest
  of the SDK family
  ([`9b941f3`](https://github.com/Reddimus/open-meteo-cpp/commit/9b941f3)).

## [0.1.2] — 2026-04-17

### Fixed

- `EnsembleParams::build_url()` now correctly targets
  `ensemble-api.open-meteo.com` (was using the forecast hostname).
  ([`895aaa8`](https://github.com/Reddimus/open-meteo-cpp/commit/895aaa8))

### Refactor

- Replace `std::ostringstream` with `std::format` throughout
  ([`dbad9ed`](https://github.com/Reddimus/open-meteo-cpp/commit/dbad9ed)).

### Performance

- Default `-march=x86-64-v3` (2017+ baseline: AVX2, BMI2, FMA) when
  `OPEN_METEO_NATIVE_ARCH=OFF`. Matches consumer Dockerfiles for
  identical FetchContent codegen.
  ([`c24c943`](https://github.com/Reddimus/open-meteo-cpp/commit/c24c943))

## [0.1.1]

### Fixed

- `HttpClient::build_url` honors absolute URLs (was double-prefixing
  the base when given a fully-qualified URL).
  ([`50cef06`](https://github.com/Reddimus/open-meteo-cpp/commit/50cef06))

## [0.1.0] — initial public release

### Added

- C++23 SDK for the Open-Meteo Weather API — all 12 endpoints
  (forecast, historical, ensemble, climate, marine, air-quality,
  flood, elevation, geocoding, etc.)
- Layered static libraries: `open_meteo_core` → `open_meteo_http`
  → `open_meteo_models` → `open_meteo_api` → `open_meteo` (INTERFACE)
- `std::expected<T, Error>` for all returns; no exceptions
- Pimpl pattern for `HttpClient` and `OpenMeteoClient`
- Built-in rate limiting + retry with exponential backoff
- Mermaid architecture diagrams + citations in README

[Unreleased]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.5.1...HEAD
[0.5.1]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.5.0...v0.5.1
[0.5.0]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.1.3...v0.2.0
[0.1.3]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/Reddimus/open-meteo-cpp/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/Reddimus/open-meteo-cpp/releases/tag/v0.1.0
