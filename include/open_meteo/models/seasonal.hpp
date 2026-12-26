// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

/// @file seasonal.hpp
/// @brief Seasonal forecast endpoint response types

#include "open_meteo/error.hpp"
#include "open_meteo/models/common.hpp"

#include <string_view>
#include <vector>

namespace open_meteo {

/// Seasonal forecast response extends WeatherResponse with additional timeseries blocks.
///
/// Open-Meteo's Seasonal Forecast API returns 6-hourly series in inherited `hourly` /
/// `hourly_units`; `six_hourly` / `six_hourly_units` remain for legacy or custom payloads.
struct SeasonalResponse : WeatherResponse {
	std::optional<TimeseriesData> six_hourly;
	std::optional<TimeseriesData> weekly;
	std::optional<TimeseriesData> monthly;
	std::optional<std::unordered_map<std::string, std::string>> six_hourly_units;
	std::optional<std::unordered_map<std::string, std::string>> weekly_units;
	std::optional<std::unordered_map<std::string, std::string>> monthly_units;
};

/// Deserialize a single SeasonalResponse from a complete JSON object.
[[nodiscard]] Result<void> deserialize_seasonal_response(std::string_view body,
														 SeasonalResponse& out);

/// Deserialize one or more SeasonalResponse objects from a JSON array (multi-coordinate batch)
/// or a single JSON object.
[[nodiscard]] Result<void> deserialize_seasonal_responses(std::string_view body,
														  std::vector<SeasonalResponse>& out);

} // namespace open_meteo
