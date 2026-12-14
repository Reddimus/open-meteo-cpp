// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

/// @file common.hpp
/// @brief Shared response models and bounded JSON deserializers.

#include "open_meteo/error.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace open_meteo {

/// Metadata about the queried location, present in every weather response
struct Location {
	double latitude{0.0};
	double longitude{0.0};
	double elevation{0.0};
	double generationtime_ms{0.0};
	int utc_offset_seconds{0};
	std::optional<std::int64_t> location_id; ///< Index in multi-coordinate batch responses
	std::string timezone;
	std::string timezone_abbreviation;
};

/// Time-indexed data; current conditions use one-element arrays.
///
/// Open-Meteo returns a "time" array alongside parallel arrays for each
/// requested variable. Numeric variables go into `values` (with `null`
/// preserved as `NaN` at the exact index); string-typed variables go into
/// `string_values`. When `timeformat=unixtime` is requested, numeric epoch
/// timestamps are populated in `unix_time` and formatted as decimal strings in `time`.
struct TimeseriesData {
	std::vector<std::string> time;
	std::vector<std::int64_t> unix_time; ///< Populated when response timestamps are numeric
	std::unordered_map<std::string, std::vector<double>> values;			 ///< variable -> values
	std::unordered_map<std::string, std::vector<std::string>> string_values; ///< string series
};

/// Generic weather API response used by forecast, historical, marine, etc.
///
/// Extends Location with optional timeseries blocks and their unit maps.
struct WeatherResponse : Location {
	std::optional<TimeseriesData> hourly;
	std::optional<TimeseriesData> daily;
	std::optional<TimeseriesData> current;
	std::optional<TimeseriesData> minutely_15;
	std::optional<std::unordered_map<std::string, std::string>> hourly_units;
	std::optional<std::unordered_map<std::string, std::string>> daily_units;
	std::optional<std::unordered_map<std::string, std::string>> current_units;
	std::optional<std::unordered_map<std::string, std::string>> minutely_15_units;
};

// ===== Deserializers (Glaze-backed, return Result<void>) =====

/// Deserialize Location metadata from a complete JSON object.
[[nodiscard]] Result<void> deserialize_location(std::string_view body, Location& out);

/// Deserialize a single WeatherResponse from a complete JSON object.
[[nodiscard]] Result<void> deserialize_weather_response(std::string_view body,
														WeatherResponse& out);

/// Deserialize one or more WeatherResponse objects from a JSON array (multi-coordinate batch)
/// or a single JSON object (normalized to a 1-element vector).
[[nodiscard]] Result<void> deserialize_weather_responses(std::string_view body,
														 std::vector<WeatherResponse>& out);

} // namespace open_meteo
