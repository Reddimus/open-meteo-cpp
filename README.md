# open-meteo-cpp

[![CI](https://github.com/Reddimus/open-meteo-cpp/actions/workflows/ci.yml/badge.svg)](https://github.com/Reddimus/open-meteo-cpp/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/Reddimus/open-meteo-cpp)](https://github.com/Reddimus/open-meteo-cpp/releases)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue.svg)](https://en.cppreference.com/w/cpp/23)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Sponsor](https://img.shields.io/badge/Sponsor-GitHub%20Sponsors-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/Reddimus)

C++23 SDK for the [Open-Meteo](https://open-meteo.com/) weather API.

JSON client for 12 core API families, with `std::expected` errors, rate limiting, and bounded retries. Additional upstream APIs and request fields are not fully covered.

## Quick Start

```cpp
#include <open_meteo/open_meteo.hpp>
#include <algorithm>
#include <iostream>
#include <string>

int main() {
    open_meteo::OpenMeteoClient client{open_meteo::OpenMeteoClient::Config{}};

    open_meteo::ForecastParams params;
    params.latitude = 40.7128;
    params.longitude = -74.0060;
    params.hourly = {"temperature_2m", "precipitation", "wind_speed_10m"};
    params.forecast_days = 3;
    params.temperature_unit = "fahrenheit";

    auto result = client.get_forecast(params);
    if (!result) {
        std::cerr << "Error: " << result.error().message << std::endl;
        return 1;
    }

    auto& forecast = *result;
    std::cout << "Location: " << forecast.latitude << ", " << forecast.longitude << std::endl;
    std::cout << "Timezone: " << forecast.timezone << std::endl;

    if (forecast.hourly) {
        auto& temps = forecast.hourly->values.at("temperature_2m");
        auto& times = forecast.hourly->time;
        for (size_t i = 0; i < std::min({times.size(), temps.size(), size_t{5}}); ++i) {
            std::cout << times[i] << ": " << temps[i] << "°F" << std::endl;
        }
    }
}
```

## Features

- **C++23** with `std::expected<T, Error>` for request and parse errors; allocation failures can throw
- **12 core API families**: Forecast, Historical Weather, Historical Forecast, Previous Runs, Ensemble, Marine, Air Quality, Climate, Seasonal Forecast, Flood, Elevation, Geocoding
- **Rate limiting**: Token bucket (configurable, defaults to 600 req/min for free tier)
- **Retry**: Exponential backoff with jitter for transient failures (429, 5xx)
- **Parameters**: String-valued API fields; helper enums provide unit conversions
- **Pimpl clients**: Private transport implementation
- **Move-only client**: Efficient resource management
- **Commercial API support**: Optional API key + customer endpoint switching
- **Thread-safe rate limiter**: Safe for concurrent use

For the Previous Runs API, single-model requests should resolve to
`model_name=<model>`. `PreviousRunsParams` now prefers `model_name` when set and
normalizes singleton `models={...}` inputs to that wire format, while preserving
`models=` for true multi-model requests.

## Building

### Requirements

- C++23 compiler (GCC 13+, Clang 19+ with libstdc++, Clang 18+ with libc++, or recent MSVC)
- CMake 3.31+
- libcurl 7.85+ development headers and a thread-safe libcurl build

### Build

```bash
make build        # Release build
make test         # Run tests
make lint         # Check formatting + explicit local-type audit
make format       # Apply formatting
make clean        # Clean build artifacts
```

### CMake Options

| Option | Default | Description |
|--------|---------|-------------|
| `OPEN_METEO_BUILD_TESTS` | ON | Build unit tests |
| `OPEN_METEO_BUILD_EXAMPLES` | ON | Build example programs |
| `OPEN_METEO_ENABLE_LTO` | ON | Link-time optimization |
| `OPEN_METEO_NATIVE_ARCH` | OFF | Use `-march=native` |
| `OPEN_METEO_ENABLE_SANITIZERS` | OFF | ASan + UBSan |

Tests, examples, and LTO default to OFF when embedded as a subproject. Release builds preserve parent flags and use portable CPU defaults.

## Using as a Dependency

### CMake FetchContent

```cmake
include(FetchContent)
FetchContent_Declare(open_meteo_cpp
    GIT_REPOSITORY https://github.com/Reddimus/open-meteo-cpp.git
    GIT_TAG v0.4.0
    GIT_SHALLOW TRUE
)
set(OPEN_METEO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(OPEN_METEO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(open_meteo_cpp)

target_link_libraries(your_app PRIVATE open_meteo::open_meteo)
```

Installed packages use `find_package(open_meteo CONFIG REQUIRED)` and the same namespaced target. `make consumers` checks both modes.

Current scalar conditions are exposed as one-element arrays. JSON parsers require a complete object and replace previous outputs on success. HTTP bodies default to a 64 MiB decompressed limit (`max_response_bytes=0` disables it).

## API Coverage

| Endpoint | Method | Status |
|----------|--------|--------|
| [Forecast](https://open-meteo.com/en/docs) | `get_forecast()` | ✅ |
| [Historical Weather](https://open-meteo.com/en/docs/historical-weather-api) | `get_historical()` | ✅ |
| [Historical Forecast](https://open-meteo.com/en/docs/historical-forecast-api) | `get_historical_forecast()` | ✅ |
| [Previous Runs](https://open-meteo.com/en/docs/previous-runs-api) | `get_previous_runs()` | ✅ |
| [Ensemble](https://open-meteo.com/en/docs/ensemble-api) | `get_ensemble()` | ✅ |
| [Marine](https://open-meteo.com/en/docs/marine-weather-api) | `get_marine()` | ✅ |
| [Air Quality](https://open-meteo.com/en/docs/air-quality-api) | `get_air_quality()` | ✅ |
| [Climate](https://open-meteo.com/en/docs/climate-api) | `get_climate()` | ✅ |
| [Seasonal Forecast](https://open-meteo.com/en/docs/seasonal-forecast-api) | `get_seasonal()` | ✅ |
| [Flood](https://open-meteo.com/en/docs/flood-api) | `get_flood()` | ✅ |
| [Elevation](https://open-meteo.com/en/docs/elevation-api) | `get_elevation()` | ✅ |
| [Geocoding](https://open-meteo.com/en/docs/geocoding-api) | `get_geocoding()` | ✅ |

## Examples

```bash
make run-forecast          # 3-day NYC forecast
make run-historical        # ERA5 historical data
make run-geocoding         # Location search
make run-air-quality       # Air quality data
```

## Architecture

```mermaid
graph TD
    A[your_app] -->|"target_link_libraries(PRIVATE open_meteo)"| B[open_meteo<br/>INTERFACE aggregator]
    B --> C[open_meteo_api<br/>OpenMeteoClient]
    B --> D[open_meteo_models<br/>Response types + Glaze meta]
    B --> E[open_meteo_http<br/>libcurl Pimpl wrapper]
    B --> F[open_meteo_core<br/>Error, RateLimiter, Retry]
    C --> D
    C --> E
    C --> F
    E --> G[libcurl]
    D --> H[Glaze]
```

### Request Flow

```mermaid
sequenceDiagram
    participant App
    participant Client as OpenMeteoClient
    participant RL as RateLimiter
    participant Retry as RetryPolicy
    participant HTTP as HttpClient
    participant API as Open-Meteo API

    App->>Client: get_forecast(params)
    Client->>Client: build_query_string(params)
    Client->>Retry: with_retry(rate_limited_get)
    Retry->>RL: acquire() per attempt
    RL-->>Retry: token granted
    Retry->>HTTP: GET /v1/forecast?lat=...
    HTTP->>API: HTTPS request
    API-->>HTTP: JSON response
    HTTP-->>Retry: HttpResponse
    Retry-->>Client: Result<HttpResponse>
    Client->>Client: parse JSON → ForecastResponse
    Client-->>App: Result<ForecastResponse>
```

## Dependencies

| Library | Purpose | Integration |
|---------|---------|-------------|
| [libcurl](https://curl.se/libcurl/) | HTTP client | System (`find_package`) |
| [Glaze](https://github.com/stephenberry/glaze) | JSON parsing | FetchContent (v9.0.0) |
| [GoogleTest](https://github.com/google/googletest) | Testing | FetchContent |

## Rate Limits (Free Tier)

| Limit | Value |
|-------|-------|
| Daily | 10,000 API calls |
| Hourly | 5,000 API calls |
| Per minute | 600 API calls |

The token bucket limits request pacing only; it does not track hourly or daily totals. Track those quotas in your application and adjust pacing for your plan. Every retry consumes a token.

## References

- [Open-Meteo API Documentation](https://open-meteo.com/en/docs) — Official API reference for all endpoints
- [Open-Meteo SDK Repository](https://github.com/open-meteo/sdk) — FlatBuffers schemas and official SDK bindings
- [Open-Meteo Pricing & Rate Limits](https://open-meteo.com/en/pricing) — Free tier limits and commercial plans
- [ERA5 Reanalysis](https://www.ecmwf.int/en/forecasts/dataset/ecmwf-reanalysis-v5) — Historical weather data source (1940-present)
- [Glaze](https://github.com/stephenberry/glaze) — JSON parsing library used by this SDK (compile-time reflection, replaced nlohmann/json in v0.2.0, 2026-05-12)
- [libcurl](https://curl.se/libcurl/) — HTTP client library used by this SDK

## Contributing

Issues and pull requests are welcome. For non-trivial changes please
open an issue first to discuss the approach. Local dev loop:

```bash
make build           # cmake -B build && cmake --build build
make test            # ctest --output-on-failure
make lint            # clang-format --dry-run -Werror
make format          # clang-format -i (call before pushing)
```

CI runs the same lint+build+test on push and PR (Ubuntu 24.04 +
macos-latest + Windows); see `.github/workflows/ci.yml`.

## License

[MIT](LICENSE.md)
