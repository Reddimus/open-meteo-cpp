// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/common.hpp"
#include "open_meteo/models/seasonal.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
	if (size > 1024U * 1024U) {
		return 0;
	}
	const std::string_view input(reinterpret_cast<const char*>(data), size);

	open_meteo::Location location{};
	(void)open_meteo::deserialize_location(input, location);

	open_meteo::WeatherResponse weather{};
	weather.latitude = 99.0;
	weather.timezone = "STALE";
	(void)open_meteo::deserialize_weather_response(input, weather);

	std::vector<open_meteo::WeatherResponse> batch;
	(void)open_meteo::deserialize_weather_responses(input, batch);

	open_meteo::SeasonalResponse seasonal{};
	(void)open_meteo::deserialize_seasonal_response(input, seasonal);

	std::vector<open_meteo::SeasonalResponse> seasonal_batch;
	(void)open_meteo::deserialize_seasonal_responses(input, seasonal_batch);

	return 0;
}
