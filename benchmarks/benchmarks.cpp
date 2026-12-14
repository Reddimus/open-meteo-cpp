// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/common.hpp"
#include "open_meteo/models/elevation.hpp"
#include "open_meteo/models/geocoding.hpp"
#include "open_meteo/models/params.hpp"

#include <algorithm>
#include <benchmark/benchmark.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "alloc_counter.hpp"

namespace {

std::string make_forecast_payload(int hours) {
	std::string json;
	json.reserve(static_cast<std::size_t>(hours) * 80);
	json += R"({"latitude":40.7128,"longitude":-74.006,"elevation":17.0,)";
	json += R"("generationtime_ms":0.45,"utc_offset_seconds":-14400,)";
	json += R"("timezone":"America/New_York","timezone_abbreviation":"EDT",)";
	json += R"("hourly_units":{"temperature_2m":"°C","precipitation":"mm",)";
	json += R"("relative_humidity_2m":"%","wind_speed_10m":"km/h"},)";
	json += R"("hourly":{"time":[)";
	for (int i = 0; i < hours; ++i) {
		char buf[40];
		std::snprintf(buf, sizeof(buf), "\"2026-05-%02dT%02d:00\"", 1 + (i / 24), i % 24);
		if (i != 0) {
			json += ',';
		}
		json += buf;
	}
	json += R"(],"temperature_2m":[)";
	for (int i = 0; i < hours; ++i) {
		if (i != 0) {
			json += ',';
		}
		if (i % 29 == 0) {
			json += "null";
		} else {
			char buf[24];
			std::snprintf(buf, sizeof(buf), "%.2f", 12.0 + 6.0 * std::sin(i * 0.13));
			json += buf;
		}
	}
	json += R"(],"precipitation":[)";
	for (int i = 0; i < hours; ++i) {
		char buf[24];
		std::snprintf(buf, sizeof(buf), "%.2f", std::max(0.0, 0.5 * std::sin(i * 0.07)));
		if (i != 0) {
			json += ',';
		}
		json += buf;
	}
	json += R"(],"relative_humidity_2m":[)";
	for (int i = 0; i < hours; ++i) {
		char buf[24];
		std::snprintf(buf, sizeof(buf), "%.1f", 55.0 + 15.0 * std::cos(i * 0.11));
		if (i != 0) {
			json += ',';
		}
		json += buf;
	}
	json += R"(],"wind_speed_10m":[)";
	for (int i = 0; i < hours; ++i) {
		char buf[24];
		std::snprintf(buf, sizeof(buf), "%.1f", 8.0 + 4.0 * std::sin(i * 0.19));
		if (i != 0) {
			json += ',';
		}
		json += buf;
	}
	json += "]}}";
	return json;
}

std::string make_ensemble_payload(int members, int days) {
	std::string json;
	json.reserve(static_cast<std::size_t>(members) * static_cast<std::size_t>(days) * 16 + 512);
	json += R"({"latitude":40.7128,"longitude":-74.006,"elevation":17.0,)";
	json += R"("generationtime_ms":1.2,"utc_offset_seconds":0,"timezone":"GMT",)";
	json += R"("timezone_abbreviation":"GMT","daily":{"time":[)";
	for (int d = 0; d < days; ++d) {
		char buf[24];
		std::snprintf(buf, sizeof(buf), "\"2026-05-%02d\"", 1 + d);
		if (d != 0) {
			json += ',';
		}
		json += buf;
	}
	json += ']';
	for (int m = 0; m < members; ++m) {
		char key[48];
		std::snprintf(key, sizeof(key), ",\"temperature_2m_max_member%02d\":[", m);
		json += key;
		for (int d = 0; d < days; ++d) {
			if (d != 0) {
				json += ',';
			}
			if ((m + d) % 17 == 0) {
				json += "null";
			} else {
				char buf[16];
				std::snprintf(buf, sizeof(buf), "%.2f", 18.0 + 0.3 * m + 0.4 * d);
				json += buf;
			}
		}
		json += ']';
	}
	json += "}}";
	return json;
}

std::string make_batch_payload(int locations, int hours) {
	const std::string single = make_forecast_payload(hours);
	std::string batch = "[";
	batch.reserve(single.size() * static_cast<std::size_t>(locations) + 64);
	for (int i = 0; i < locations; ++i) {
		if (i != 0) {
			batch += ',';
		}
		batch += single;
	}
	batch += ']';
	return batch;
}

void report_alloc_counters(benchmark::State& state, std::size_t bytes_per_op,
						   const open_meteo::bench::AllocStats& stats) {
	const double iters = static_cast<double>(std::max<std::int64_t>(state.iterations(), 1));
	state.SetBytesProcessed(static_cast<std::int64_t>(bytes_per_op) * state.iterations());
	state.counters["allocs/op"] = static_cast<double>(stats.allocations) / iters;
	state.counters["bytes_alloc/op"] = static_cast<double>(stats.bytes) / iters;
}

void BM_DecodeForecast7DayHourly(benchmark::State& state) {
	const std::string payload = make_forecast_payload(168);
	open_meteo::bench::reset_alloc_stats();
	open_meteo::bench::set_alloc_tracking(true);
	for ([[maybe_unused]] benchmark::State::StateIterator::Value ignored : state) {
		open_meteo::WeatherResponse resp;
		open_meteo::Result<void> res = open_meteo::deserialize_weather_response(payload, resp);
		benchmark::DoNotOptimize(res);
		benchmark::DoNotOptimize(resp);
	}
	open_meteo::bench::set_alloc_tracking(false);
	report_alloc_counters(state, payload.size(), open_meteo::bench::read_alloc_stats());
}

void BM_DecodeEnsemble30Members16Days(benchmark::State& state) {
	const std::string payload = make_ensemble_payload(30, 16);
	open_meteo::bench::reset_alloc_stats();
	open_meteo::bench::set_alloc_tracking(true);
	for ([[maybe_unused]] benchmark::State::StateIterator::Value ignored : state) {
		open_meteo::WeatherResponse resp;
		open_meteo::Result<void> res = open_meteo::deserialize_weather_response(payload, resp);
		benchmark::DoNotOptimize(res);
		benchmark::DoNotOptimize(resp);
	}
	open_meteo::bench::set_alloc_tracking(false);
	report_alloc_counters(state, payload.size(), open_meteo::bench::read_alloc_stats());
}

void BM_DecodeMultiCoordinateBatch8(benchmark::State& state) {
	const std::string payload = make_batch_payload(8, 24);
	open_meteo::bench::reset_alloc_stats();
	open_meteo::bench::set_alloc_tracking(true);
	for ([[maybe_unused]] benchmark::State::StateIterator::Value ignored : state) {
		std::vector<open_meteo::WeatherResponse> batch;
		open_meteo::Result<void> res = open_meteo::deserialize_weather_responses(payload, batch);
		benchmark::DoNotOptimize(res);
		benchmark::DoNotOptimize(batch);
	}
	open_meteo::bench::set_alloc_tracking(false);
	report_alloc_counters(state, payload.size(), open_meteo::bench::read_alloc_stats());
}

void BM_DecodeGeocodingReflected(benchmark::State& state) {
	const std::string payload = R"({
		"results": [
			{"id":5128581,"name":"New York","latitude":40.7128,"longitude":-74.006,
			 "elevation":10.0,"timezone":"America/New_York","country":"United States",
			 "country_code":"US","feature_code":"PPL","admin1":"New York",
			 "population":8175133,"postcodes":["10001","10002"]},
			{"id":2950159,"name":"Berlin","latitude":52.52437,"longitude":13.41053,
			 "elevation":74.0,"timezone":"Europe/Berlin","country":"Germany",
			 "country_code":"DE","feature_code":"PPLC","admin1":"State of Berlin",
			 "population":3426354,"postcodes":["10967","13347"]}
		],
		"generationtime_ms": 0.31
	})";
	open_meteo::bench::reset_alloc_stats();
	open_meteo::bench::set_alloc_tracking(true);
	for ([[maybe_unused]] benchmark::State::StateIterator::Value ignored : state) {
		open_meteo::GeocodingResponse resp;
		open_meteo::Result<void> res = open_meteo::deserialize_geocoding_response(payload, resp);
		benchmark::DoNotOptimize(res);
		benchmark::DoNotOptimize(resp);
	}
	open_meteo::bench::set_alloc_tracking(false);
	report_alloc_counters(state, payload.size(), open_meteo::bench::read_alloc_stats());
}

void BM_BuildForecastQuery(benchmark::State& state) {
	open_meteo::ForecastParams params;
	params.latitudes = {40.7128, 52.52, 35.6762, -33.8688};
	params.longitudes = {-74.006, 13.41, 139.6503, 151.2093};
	params.hourly = std::vector<std::string>{"temperature_2m", "precipitation", "wind_speed_10m",
											 "relative_humidity_2m"};
	params.daily = std::vector<std::string>{"temperature_2m_max", "temperature_2m_min"};
	params.models = std::vector<std::string>{"gfs_seamless", "ecmwf_ifs025", "icon_seamless"};
	params.forecast_days = 16;
	params.timezone = "America/New_York";
	params.timeformat = "unixtime";

	open_meteo::bench::reset_alloc_stats();
	open_meteo::bench::set_alloc_tracking(true);
	std::size_t query_len = 0;
	for ([[maybe_unused]] benchmark::State::StateIterator::Value ignored : state) {
		std::string query = params.build_query_string();
		query_len = query.size();
		benchmark::DoNotOptimize(query);
	}
	open_meteo::bench::set_alloc_tracking(false);
	report_alloc_counters(state, query_len, open_meteo::bench::read_alloc_stats());
}

BENCHMARK(BM_DecodeForecast7DayHourly);
BENCHMARK(BM_DecodeEnsemble30Members16Days);
BENCHMARK(BM_DecodeMultiCoordinateBatch8);
BENCHMARK(BM_DecodeGeocodingReflected);
BENCHMARK(BM_BuildForecastQuery);

} // namespace
