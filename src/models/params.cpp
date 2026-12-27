// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/params.hpp"

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace open_meteo {

namespace {

std::string encode(std::string_view value) {
	constexpr char hex[] = "0123456789ABCDEF";
	std::string out;
	out.reserve(value.size());
	for (const unsigned char c : value) {
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
			c == '-' || c == '_' || c == '.' || c == '~') {
			out += static_cast<char>(c);
		} else {
			const unsigned int byte = c;
			out += '%';
			out += hex[byte >> 4U];
			out += hex[byte & 15U];
		}
	}
	return out;
}

void ensure_separator(std::string& query) {
	query += query.empty() ? '?' : '&';
}

template <typename T>
void append_opt(std::string& query, const std::string& key, const std::optional<T>& value) {
	if (value) {
		append_param(query, key, *value);
	}
}

void append_opt_list(std::string& query, const std::string& key,
					 const std::optional<std::vector<std::string>>& values) {
	if (values) {
		append_list_param(query, key, *values);
	}
}

void append_coordinates(std::string& query, const CoordinateParams& coords) {
	if (!coords.latitudes.empty()) {
		append_double_list_param(query, "latitude", coords.latitudes);
	} else {
		append_param(query, "latitude", coords.latitude);
	}
	if (!coords.longitudes.empty()) {
		append_double_list_param(query, "longitude", coords.longitudes);
	} else {
		append_param(query, "longitude", coords.longitude);
	}
}

void append_units(std::string& query, const UnitParams& units) {
	append_opt(query, "temperature_unit", units.temperature_unit);
	append_opt(query, "wind_speed_unit", units.wind_speed_unit);
	append_opt(query, "precipitation_unit", units.precipitation_unit);
}

void append_temporal(std::string& query, const TemporalParams& temporal) {
	append_opt(query, "timezone", temporal.timezone);
	append_opt(query, "timeformat", temporal.timeformat);
	append_opt(query, "cell_selection", temporal.cell_selection);
	append_opt(query, "start_date", temporal.start_date);
	append_opt(query, "end_date", temporal.end_date);
}

void append_forecast_body(std::string& query, const ForecastFields& params, bool include_models) {
	append_coordinates(query, params);
	append_opt_list(query, "hourly", params.hourly);
	append_opt_list(query, "daily", params.daily);
	append_opt_list(query, "current", params.current);
	append_opt_list(query, "minutely_15", params.minutely_15);
	append_opt(query, "forecast_days", params.forecast_days);
	append_opt(query, "past_days", params.past_days);
	append_opt(query, "forecast_hours", params.forecast_hours);
	append_opt(query, "past_hours", params.past_hours);
	append_opt(query, "forecast_minutely_15", params.forecast_minutely_15);
	append_opt(query, "past_minutely_15", params.past_minutely_15);
	if (include_models) {
		append_opt_list(query, "models", params.models);
	}
	append_units(query, params);
	append_temporal(query, params);
	append_opt(query, "tilt", params.tilt);
	append_opt(query, "azimuth", params.azimuth);
}

template <typename T, typename FormatFn>
void append_joined_list(std::string& query, const std::string& key, const std::vector<T>& values,
						FormatFn&& format_item) {
	if (values.empty()) {
		return;
	}
	ensure_separator(query);
	query += encode(key);
	query += '=';
	for (std::size_t i = 0; i < values.size(); ++i) {
		if (i > 0) {
			query += ',';
		}
		query += encode(format_item(values[i]));
	}
}

} // namespace

// ===== Public query string builder helpers =====

void append_param(std::string& query, const std::string& key, const std::string& value) {
	ensure_separator(query);
	query += encode(key);
	query += '=';
	query += encode(value);
}

void append_list_param(std::string& query, const std::string& key,
					   const std::vector<std::string>& values) {
	append_joined_list(query, key, values,
					   [](const std::string& v) -> std::string_view { return v; });
}

void append_double_list_param(std::string& query, const std::string& key,
							  const std::vector<double>& values) {
	append_joined_list(query, key, values, [](double v) { return std::format("{}", v); });
}

void append_param(std::string& query, const std::string& key, double value) {
	// Default float format uses std::to_chars shortest round-trippable representation.
	append_param(query, key, std::format("{}", value));
}

void append_param(std::string& query, const std::string& key, int value) {
	append_param(query, key, std::to_string(value));
}

void append_param(std::string& query, const std::string& key, bool value) {
	append_param(query, key, std::string(value ? "true" : "false"));
}

// ===== Endpoint query serializers =====

std::string ForecastParams::build_query_string() const {
	std::string query;
	append_forecast_body(query, *this, true);
	return query;
}

std::string HistoricalParams::build_query_string() const {
	std::string query;
	append_coordinates(query, *this);
	append_param(query, "start_date", start_date);
	append_param(query, "end_date", end_date);
	append_opt_list(query, "hourly", hourly);
	append_opt_list(query, "daily", daily);
	append_opt_list(query, "models", models);
	append_units(query, *this);
	append_opt(query, "timezone", timezone);
	append_opt(query, "timeformat", timeformat);
	append_opt(query, "cell_selection", cell_selection);
	append_opt(query, "tilt", tilt);
	append_opt(query, "azimuth", azimuth);
	return query;
}

std::string PreviousRunsParams::build_query_string() const {
	std::string query;
	append_forecast_body(query, *this, false);
	if (model_name) {
		append_param(query, "model_name", *model_name);
	} else if (models) {
		append_list_param(query, "models", *models);
	}
	append_opt(query, "previous_day", previous_day);
	return query;
}

std::string MarineParams::build_query_string() const {
	std::string query;
	append_coordinates(query, *this);
	append_opt_list(query, "hourly", hourly);
	append_opt_list(query, "daily", daily);
	append_opt_list(query, "current", current);
	append_opt_list(query, "models", models);
	append_temporal(query, *this);
	append_opt(query, "forecast_days", forecast_days);
	append_opt(query, "past_days", past_days);
	append_opt(query, "length_unit", length_unit);
	return query;
}

std::string AirQualityParams::build_query_string() const {
	std::string query;
	append_coordinates(query, *this);
	append_opt_list(query, "hourly", hourly);
	append_opt_list(query, "current", current);
	append_opt(query, "domains", domains);
	append_temporal(query, *this);
	append_opt(query, "forecast_days", forecast_days);
	append_opt(query, "past_days", past_days);
	return query;
}

std::string ClimateParams::build_query_string() const {
	std::string query;
	append_coordinates(query, *this);
	append_opt_list(query, "daily", daily);
	append_opt(query, "start_date", start_date);
	append_opt(query, "end_date", end_date);
	append_opt_list(query, "models", models);
	append_units(query, *this);
	append_opt(query, "timeformat", timeformat);
	append_opt(query, "cell_selection", cell_selection);
	append_opt(query, "disable_bias_correction", disable_bias_correction);
	return query;
}

std::string SeasonalParams::build_query_string() const {
	std::string query;
	append_coordinates(query, *this);
	if (hourly && six_hourly) {
		std::vector<std::string> combined = *hourly;
		combined.insert(combined.end(), six_hourly->begin(), six_hourly->end());
		append_list_param(query, "hourly", combined);
	} else if (hourly) {
		append_list_param(query, "hourly", *hourly);
	} else {
		append_opt_list(query, "hourly", six_hourly);
	}
	append_opt_list(query, "daily", daily);
	append_opt_list(query, "weekly", weekly);
	append_opt_list(query, "monthly", monthly);
	append_opt_list(query, "models", models);
	append_units(query, *this);
	append_temporal(query, *this);
	append_opt(query, "forecast_days", forecast_days);
	append_opt(query, "past_days", past_days);
	return query;
}

std::string FloodParams::build_query_string() const {
	std::string query;
	append_coordinates(query, *this);
	append_opt_list(query, "daily", daily);
	append_opt_list(query, "models", models);
	append_temporal(query, *this);
	append_opt(query, "ensemble", ensemble);
	append_opt(query, "forecast_days", forecast_days);
	append_opt(query, "past_days", past_days);
	return query;
}

std::string ElevationParams::build_query_string() const {
	std::string query;
	append_coordinates(query, *this);
	return query;
}

std::string GeocodingParams::build_query_string() const {
	std::string query;
	append_param(query, "name", name);
	append_opt(query, "count", count);
	append_opt(query, "language", language);
	append_opt(query, "countryCode", country_code);
	append_opt(query, "format", format);
	return query;
}

} // namespace open_meteo
