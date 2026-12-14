// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/seasonal.hpp"

#include <string_view>
#include <vector>

#include "common_glaze_detail.hpp"

namespace open_meteo {
namespace {

void populate_seasonal_from_generic(const glz::generic& root, SeasonalResponse& out) {
	detail::populate_weather(root, static_cast<WeatherResponse&>(out));
	out.six_hourly = detail::grab_timeseries(root, "six_hourly");
	out.weekly = detail::grab_timeseries(root, "weekly");
	out.monthly = detail::grab_timeseries(root, "monthly");
	out.six_hourly_units = detail::grab_units_map(root, "six_hourly_units");
	out.weekly_units = detail::grab_units_map(root, "weekly_units");
	out.monthly_units = detail::grab_units_map(root, "monthly_units");
}

} // namespace

Result<void> deserialize_seasonal_response(std::string_view body, SeasonalResponse& out) {
	return detail::deserialize_object(body, out, populate_seasonal_from_generic);
}

Result<void> deserialize_seasonal_responses(std::string_view body,
											std::vector<SeasonalResponse>& out) {
	return detail::deserialize_object_or_array(body, out, populate_seasonal_from_generic);
}

} // namespace open_meteo
