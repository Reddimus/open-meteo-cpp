# open-meteo-cpp

[![CI](https://github.com/Reddimus/open-meteo-cpp/actions/workflows/ci.yml/badge.svg)](https://github.com/Reddimus/open-meteo-cpp/actions/workflows/ci.yml)
[![Docs](https://github.com/Reddimus/open-meteo-cpp/actions/workflows/docs.yml/badge.svg)](https://reddimus.github.io/open-meteo-cpp/)
[![Release](https://img.shields.io/github/v/release/Reddimus/open-meteo-cpp)](https://github.com/Reddimus/open-meteo-cpp/releases)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue.svg)](https://en.cppreference.com/w/cpp/23)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Sponsor](https://img.shields.io/badge/Sponsor-GitHub%20Sponsors-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/Reddimus)

A lean, production-hardened C++23 client library for the [Open-Meteo](https://open-meteo.com/) weather, climate, marine, air-quality, and geocoding APIs.

**What it does (plain English):** Open-Meteo publishes global weather forecasts, historical archives back to 1940, multi-model ensembles, ocean wave models, pollen and AQI feeds, river-flood projections, elevation lookups, and city search—free for non-commercial use with no API key required, and scalable via commercial customer plans. `open-meteo-cpp` gives C++ applications a strongly typed, rate-limited, retry-safe client that decodes dense numeric JSON timeseries quickly without leaking third-party JSON headers into your build.

## Try It in One Command

```bash
git clone https://github.com/Reddimus/open-meteo-cpp.git && cd open-meteo-cpp && make run-forecast
```

Or build the optional `open-meteo-fetch` CLI for forecasts, multi-city batches, air quality, and geocoding:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPEN_METEO_BUILD_CLI=ON
cmake --build build --target open-meteo-fetch -j
./build/open-meteo-fetch forecast 40.7128 -74.0060 --fahrenheit
```

## Quick Start

```cpp
#include <open_meteo/open_meteo.hpp>

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

int main() {
    open_meteo::OpenMeteoClient client{open_meteo::OpenMeteoClient::Config{}};

    open_meteo::ForecastParams params;
    params.latitude = 40.7128;
    params.longitude = -74.0060;
    params.hourly = std::vector<std::string>{"temperature_2m", "precipitation", "wind_speed_10m"};
    params.forecast_days = 3;
    params.temperature_unit = "fahrenheit";

    open_meteo::Result<open_meteo::ForecastResponse> result = client.get_forecast(params);
    if (!result) {
        std::cerr << "Error: " << result.error().message << '\n';
        return 1;
    }

    const open_meteo::ForecastResponse& forecast = *result;
    std::cout << "Location: " << forecast.latitude << ", " << forecast.longitude << '\n';
    std::cout << "Timezone: " << forecast.timezone << '\n';

    if (forecast.hourly) {
        const std::vector<double>& temps = forecast.hourly->values.at("temperature_2m");
        const std::vector<std::string>& times = forecast.hourly->time;
        for (std::size_t i = 0; i < std::min({times.size(), temps.size(), std::size_t{5}}); ++i) {
            std::cout << times[i] << ": " << temps[i] << "°F\n";
        }
    }
    return 0;
}
```

## Visual Tour

### Architecture & Token-Bucket Pacing

![open-meteo-cpp layered architecture and request pacing pipeline](docs/assets/architecture.svg)

### CLI Demo (`open-meteo-fetch`)

![open-meteo-fetch terminal demo](docs/assets/demo.gif)

Static output preview:

```text
$ open-meteo-fetch forecast 40.7128 -74.0060 --fahrenheit
Location  : (40.71, -73.99)  elev=32.00m  tz=America/New_York
Current   : 2026-12-14T04:15  temp=48.20°F  wind=5.80 km/h

  Timestamp           Temp (°F)   Precip (mm)
  ------------------  ----------  -----------
  2026-12-14T00:00         48.30         0.00
  2026-12-14T01:00         48.40         0.00
  2026-12-14T02:00         48.30         0.00
  2026-12-14T03:00         48.80         0.00

$ open-meteo-fetch batch 40.7128,52.52,35.6762 -74.0060,13.41,139.6503
Batch results (3 locations):
  [0] (40.71, -73.99)  temp=9.00°C  elev=32.00m
  [1] (52.51, 13.42)   temp=-0.60°C elev=38.00m
  [2] (35.70, 139.62)  temp=7.60°C  elev=37.00m

$ open-meteo-fetch geocode Berlin --country DE --count 3
  Berlin (DE)     lat=52.5244  lon=13.4105  tz=Europe/Berlin
  Berlin (DE)     lat=54.0352  lon=10.4491  tz=Europe/Berlin
  Berlingen (DE)  lat=50.2389  lon=6.71934  tz=Europe/Berlin
```

### Request Flow

```mermaid
sequenceDiagram
    participant App
    participant Client as OpenMeteoClient
    participant Retry as RetryPolicy
    participant RL as RateLimiter
    participant HTTP as HttpClient
    participant API as Open-Meteo API

    App->>Client: get_forecast(params) / get_forecast_batch(params)
    Client->>Client: resolve_url() + build_query_string()
    Client->>Retry: with_retry(rate_limited_get)
    Retry->>RL: acquire() per attempt
    RL-->>Retry: token granted
    Retry->>HTTP: GET /v1/forecast?...
    HTTP->>API: HTTPS request (+ optional encoded apikey)
    API-->>HTTP: JSON object or multi-coordinate array
    HTTP-->>Retry: HttpResponse
    Retry-->>Client: Result<HttpResponse>
    Client->>Client: Glaze bounded decode -> WeatherResponse
    Client-->>App: Result<T>
```

## Features

- **C++23 `std::expected<T, Error>` API**: Request, HTTP, and parse failures return `Error`; allocation failures propagate normally.
- **12 core API families + Satellite Radiation**: Single-location and multi-coordinate JSON array batch methods (`get_*_batch()`).
- **Dynamic keys & null-to-NaN preservation**: Any upstream hourly/daily/current/minutely-15 variable name works automatically, preserving `null` positions as `NaN` and scalar current conditions as one-element arrays.
- **`unixtime` & ISO-8601 timestamps**: `timeformat=unixtime` populates exact `std::int64_t` values in `TimeseriesData::unix_time` alongside string timestamps in `TimeseriesData::time`.
- **Pimpl ABI boundary & private Glaze 9.1.0**: Neither libcurl nor Glaze headers leak into downstream consumer includes.
- **Thread-safe token bucket & bounded retry**: Configurable pacing (default 600 req/min free tier) where every retry attempt re-acquires a token; exponential backoff with capped jitter on 429, 5xx, and timeouts.
- **Commercial & self-hosted routing**: Optional URL-encoded `api_key`, automatic `customer-` subdomain switching, and `base_url_override` for self-hosted Open-Meteo clusters.

## 12-Family Endpoint Matrix

| # | Endpoint Family | Single Method | Batch Method | Highlight Parameters |
|---|-----------------|---------------|--------------|----------------------|
| 1 | [Forecast](https://open-meteo.com/en/docs) | `get_forecast()` | `get_forecast_batch()` | `hourly`, `daily`, `current`, `minutely_15`, `models`, `timeformat`, `tilt`, `azimuth` |
| 2 | [Historical Weather](https://open-meteo.com/en/docs/historical-weather-api) | `get_historical()` | `get_historical_batch()` | `start_date`, `end_date`, `models`, `timeformat`, `cell_selection`, `tilt`, `azimuth` |
| 3 | [Historical Forecast](https://open-meteo.com/en/docs/historical-forecast-api) | `get_historical_forecast()` | `get_historical_forecast_batch()` | `hourly`, `daily`, `minutely_15`, `models`, `start_date`, `end_date` |
| 4 | [Previous Runs](https://open-meteo.com/en/docs/previous-runs-api) | `get_previous_runs()` | `get_previous_runs_batch()` | `models`, `_previous_dayN` variables, `hourly`, `daily` |
| 5 | [Ensemble](https://open-meteo.com/en/docs/ensemble-api) | `get_ensemble()` | `get_ensemble_batch()` | Multi-model `models`, `forecast_days` (16+), per-member series |
| 6 | [Marine](https://open-meteo.com/en/docs/marine-weather-api) | `get_marine()` | `get_marine_batch()` | `marine-api.open-meteo.com`, `models`, `length_unit`, wave/swell/current variables |
| 7 | [Air Quality](https://open-meteo.com/en/docs/air-quality-api) | `get_air_quality()` | `get_air_quality_batch()` | `domains` (`auto`/`cams_europe`/`cams_global`), pollen, PM2.5/PM10, US/EU AQI |
| 8 | [Climate](https://open-meteo.com/en/docs/climate-api) | `get_climate()` | `get_climate_batch()` | CMIP6 `models`, `daily`, `disable_bias_correction`, `timeformat` |
| 9 | [Seasonal Forecast](https://open-meteo.com/en/docs/seasonal-forecast-api) | `get_seasonal()` | `get_seasonal_batch()` | `hourly` (6-hourly), `daily`, `weekly`, `monthly`, `models`, `forecast_days` |
| 10 | [Flood](https://open-meteo.com/en/docs/flood-api) | `get_flood()` | `get_flood_batch()` | GloFAS `models`, `ensemble`, `daily`, `forecast_days`, `past_days` |
| 11 | [Elevation](https://open-meteo.com/en/docs/elevation-api) | `get_elevation()` | `get_elevation()` (`latitudes`/`longitudes`) | Single or comma-separated coordinate arrays |
| 12 | [Geocoding](https://open-meteo.com/en/docs/geocoding-api) | `get_geocoding()` | — | `name`, `count`, `language`, `country_code` (`countryCode`), `format` |

Also included: `get_satellite_radiation()` / `get_satellite_radiation_batch()` targeting `satellite-api.open-meteo.com/v1/archive` (`eumetsat_sarah3`, `jma_jaxa_himawari`, `tilt`, `azimuth`).

For the Previous Runs API, `PreviousRunsParams` serializes `models` as `models=` for both single-model and multi-model requests; select archived lead-time offsets via variable suffixes such as `temperature_2m_previous_day1` (`model_name`/`previous_day` remain optional compatibility overrides).

## Requirements & Compiler Floors

| Requirement | Minimum Version |
|-------------|-----------------|
| C++ Standard | C++23 |
| GCC | 13+ (tested through GCC 14/15) |
| Clang | 18+ with libc++ / 19+ with libstdc++ / AppleClang 16+ |
| MSVC | Visual Studio 2022 17.14+ (MSVC 19.44+) |
| CMake | 3.31+ |
| libcurl | 7.85+ (thread-safe build) |

## Building & Options

[Build and test from source on Windows 11 or Ubuntu under WSL 2](CONTRIBUTING.md#windows-11-and-ubuntu-on-wsl).

```bash
make build           # Release build
make debug           # Debug build (build-debug/)
make test            # Build and run CTest suite (unit, loopback HTTP, property, corpus replay)
make lint            # clang-format check + explicit local-type audit
make format          # Apply clang-format in place
make docs            # Build Doxygen HTML reference (build-docs/html/)
make consumers       # Verify installed package and FetchContent builds
make clean           # Remove build artifacts
```

### CMake Options

| Option | Default | Description |
|--------|---------|-------------|
| `OPEN_METEO_BUILD_TESTS` | `ON` (top-level) | Build unit, property, loopback HTTP, and corpus-replay tests |
| `OPEN_METEO_BUILD_EXAMPLES` | `ON` (top-level) | Build live example programs under `examples/` |
| `OPEN_METEO_BUILD_CLI` | `OFF` | Build the `open-meteo-fetch` CLI binary |
| `OPEN_METEO_BUILD_BENCHMARKS` | `OFF` | Build the Google Benchmark (`v1.10.0`) decode & allocation suite |
| `OPEN_METEO_BUILD_FUZZERS` | `OFF` | Build LLVM Clang `libFuzzer` targets under `tests/fuzz/` |
| `OPEN_METEO_ENABLE_LTO` | `ON` (top-level) | Enable interprocedural optimization in Release builds |
| `OPEN_METEO_NATIVE_ARCH` | `OFF` | Enable `-march=native` in Release builds |
| `OPEN_METEO_WARNINGS_AS_ERRORS` | `OFF` | Add `-Werror` to all maintained SDK targets |
| `OPEN_METEO_ENABLE_SANITIZERS` | `OFF` | Enable ASan + UBSan (`-fno-sanitize-recover=all`) |
| `OPEN_METEO_ENABLE_THREAD_SANITIZER` | `OFF` | Enable ThreadSanitizer (`-fsanitize=thread`) |

Tests, examples, and LTO default to `OFF` when embedded as a subproject. Release builds preserve parent compiler flags and portable CPU defaults.

## Using as a Dependency

### CMake FetchContent

```cmake
include(FetchContent)
FetchContent_Declare(open_meteo_cpp
    GIT_REPOSITORY https://github.com/Reddimus/open-meteo-cpp.git
    GIT_TAG v0.5.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(open_meteo_cpp)

target_link_libraries(your_app PRIVATE open_meteo::open_meteo)
```

### Installed CMake Package

```cmake
find_package(open_meteo 0.5.0 CONFIG REQUIRED)
target_link_libraries(your_app PRIVATE open_meteo::open_meteo)
```

### vcpkg & Homebrew Scaffolding

- **vcpkg**: Root [`vcpkg.json`](vcpkg.json) supports manifest mode; overlay port and registry scaffolding live under [`ports/open-meteo-cpp/`](ports/open-meteo-cpp/) and [`versions/`](versions/).
- **Homebrew**: Formula scaffolding lives at [`Formula/open-meteo-cpp.rb`](Formula/open-meteo-cpp.rb) (install with `--HEAD` until tagged release checksums are pinned).

## Runtime Contracts & Limits

- Current scalar conditions are exposed as one-element arrays (`time.size() == 1`).
- JSON parsers require a complete bounded document, reject malformed unknown fields and trailing tokens, and replace previous output contents on success.
- HTTP bodies default to a 64 MiB decompressed limit (`HttpClientConfig::max_response_bytes = 0` disables it).
- Free-tier pacing defaults to 600 req/min (burst 10, 100 ms refill). The token bucket limits request pacing only; track hourly (5,000) and daily (10,000) quotas in your application. Every retry consumes a token.

## Dependencies

| Library | Purpose | Integration |
|---------|---------|-------------|
| [libcurl](https://curl.se/libcurl/) | HTTP transport | System (`find_package(CURL 7.85 REQUIRED)`) |
| [Glaze](https://github.com/stephenberry/glaze) | JSON parsing | FetchContent URL+SHA256 (`v9.1.0`, private) |
| [GoogleTest](https://github.com/google/googletest) | Unit & property testing | FetchContent URL+SHA256 (`v1.18.0`, opt-in) |
| [Google Benchmark](https://github.com/google/benchmark) | Microbenchmarks | FetchContent URL+SHA256 (`v1.10.0`, opt-in) |

## Examples & Documentation

```bash
make run-forecast          # 3-day NYC forecast
make run-historical        # ERA5 historical archive
make run-geocoding         # Location search
make run-air-quality       # PM2.5 / PM10 / US AQI
make run-ensemble          # Multi-model 16-day ensemble
```

- [API Reference (Doxygen)](https://reddimus.github.io/open-meteo-cpp/)
- [Contributing Guide](CONTRIBUTING.md)
- [Changelog](CHANGELOG.md)
- [Open-Meteo API Documentation](https://open-meteo.com/en/docs)
- [Open-Meteo Schema Reference](https://github.com/open-meteo/sdk)

## License

[MIT](LICENSE.md)
