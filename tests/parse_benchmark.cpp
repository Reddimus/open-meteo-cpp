// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
//
// Microbenchmark: parse a representative Open-Meteo forecast response 1k
// times. CTest bounds wall time separately from the throughput check.
//
// Historical baseline (recorded at migration time on x86_64-v3, GCC 13.3,
// -O3 -DNDEBUG, payload=7.95KB, iters=1000):
//
//     nlohmann/json v3.11.3 :  ~150 us/op  (pre-migration baseline)
//     glaze v7.6.0          :   ~41 us/op  (post-migration)
//     speedup               :   3.4-4.0x
//
// The pre-migration nlohmann path lived in tests/parse_benchmark.cpp at the
// time of the Glaze migration commit; it has since been removed along with
// the nlohmann FetchContent dep. Re-introduce a side-by-side bench only if
// a future regression suspicion warrants it.

#include "open_meteo/models/common.hpp"
#include "open_meteo/models/forecast.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>

namespace {

// Process CPU time excludes scheduling delays on busy runners.
double process_time_ms() {
#ifdef _WIN32
	// The Microsoft CRT's clock() measures wall time.
	FILETIME created{}, exited{}, kernel{}, user{};
	if (!::GetProcessTimes(::GetCurrentProcess(), &created, &exited, &kernel, &user)) {
		return -1.0;
	}
	const auto ticks = [](FILETIME time) {
		return (static_cast<std::uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
	};
	// FILETIME ticks are 100 nanoseconds each.
	return static_cast<double>(ticks(kernel) + ticks(user)) / 10000.0;
#else
	const std::clock_t ticks = std::clock();
	return ticks == static_cast<std::clock_t>(-1)
			   ? -1.0
			   : 1000.0 * static_cast<double>(ticks) / CLOCKS_PER_SEC;
#endif
}

// 24-hour-step temperatures + precipitation + relative_humidity, plus a
// string-typed weather_code series. Mimics a typical 7-day hourly forecast
// (168 points / variable). Roughly 8 KB of JSON.
std::string make_payload() {
	std::string json;
	json.reserve(32 * 1024);
	json += R"({"latitude":40.7128,"longitude":-74.006,"elevation":17.0,)";
	json += R"("generationtime_ms":0.45,"utc_offset_seconds":-14400,)";
	json += R"("timezone":"America/New_York","timezone_abbreviation":"EDT",)";
	json += R"("hourly_units":{"temperature_2m":"°C","precipitation":"mm",)";
	json += R"("relative_humidity_2m":"%","weather_code":"wmo"},)";
	json += R"("hourly":{"time":[)";
	constexpr int kHours = 168;
	for (int i = 0; i < kHours; ++i) {
		char buf[64];
		std::snprintf(buf, sizeof(buf), "\"2026-05-11T%02d:00\"", i % 24);
		if (i != 0) {
			json += ',';
		}
		json += buf;
	}
	json += R"(],"temperature_2m":[)";
	for (int i = 0; i < kHours; ++i) {
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.2f", 10.0 + 5.0 * std::sin(i * 0.13));
		if (i != 0) {
			json += ',';
		}
		json += buf;
	}
	json += R"(],"precipitation":[)";
	for (int i = 0; i < kHours; ++i) {
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.2f", std::max(0.0, 0.5 * std::sin(i * 0.07)));
		if (i != 0) {
			json += ',';
		}
		json += buf;
	}
	json += R"(],"relative_humidity_2m":[)";
	for (int i = 0; i < kHours; ++i) {
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.1f", 55.0 + 15.0 * std::cos(i * 0.11));
		if (i != 0) {
			json += ',';
		}
		json += buf;
	}
	json += R"(],"weather_code":[)";
	const char* codes[] = {"\"clear\"", "\"partly_cloudy\"", "\"overcast\"", "\"rain\""};
	for (int i = 0; i < kHours; ++i) {
		if (i != 0) {
			json += ',';
		}
		json += codes[i % 4];
	}
	json += "]}}";
	return json;
}

} // namespace

int main(int argc, char** argv) {
	const std::string payload = make_payload();
	// CTest's generator expression can expand to an empty argument in Release.
	const bool timed = argc < 2 || std::string_view(argv[1]) != "--no-timing";
	const int iterations = timed ? 1000 : 1;

	// Warmup — let the allocator and CPU settle.
	for (int i = 0; timed && i < 50; ++i) {
		open_meteo::WeatherResponse warm;
		(void)open_meteo::deserialize_weather_response(payload, warm);
	}

	const double start = process_time_ms();
	std::size_t glaze_checksum = 0;
	for (int i = 0; i < iterations; ++i) {
		open_meteo::WeatherResponse resp;
		open_meteo::Result<void> r = open_meteo::deserialize_weather_response(payload, resp);
		if (!r) {
			std::fprintf(stderr, "glaze parse failed: %s\n", r.error().message.c_str());
			return 1;
		}
		if (resp.hourly && !resp.hourly->time.empty()) {
			glaze_checksum += resp.hourly->time.size();
		}
	}
	const double finish = process_time_ms();

	if (glaze_checksum != static_cast<std::size_t>(168) * iterations) {
		std::fprintf(stderr, "checksum mismatch: glaze=%zu (expected %d)\n", glaze_checksum,
					 168 * iterations);
		return 1;
	}

	std::printf("parse_benchmark: payload=%zuB iters=%d\n", payload.size(), iterations);
	if (!timed) {
		return 0;
	}
	if (start < 0.0 || finish < start) {
		std::fprintf(stderr, "Could not measure parse time\n");
		return 1;
	}
	const double glaze_ms = finish - start;
	const double us_per_op = glaze_ms * 1000.0 / iterations;
	std::printf("  glaze: %8.3f ms total  (%8.3f us/op)\n", glaze_ms, us_per_op);

	// The optimized migration baseline was about 41 us/op on x86_64-v3.
	constexpr double kMaxUsPerOp = 200.0;
	if (us_per_op > kMaxUsPerOp) {
		std::fprintf(stderr, "REGRESSION: %.3f us/op exceeds cap of %.0f us/op\n", us_per_op,
					 kMaxUsPerOp);
		return 1;
	}
	return 0;
}
