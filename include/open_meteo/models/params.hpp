// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

/// @file params.hpp
/// @brief Request parameter structs for all Open-Meteo API endpoints
///
/// Each struct models the query parameters accepted by its endpoint.
/// Call build_query_string() to serialize into a percent-encoded URL query string.

#include "open_meteo/types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace open_meteo {

// ===== Query string builder helpers =====

/// URL-encode a single string parameter and append to query string
void append_param(std::string& query, const std::string& key, const std::string& value);
inline void append_param(std::string& query, const std::string& key, const char* value) {
	append_param(query, key, std::string(value ? value : ""));
}

/// Append a comma-separated list of string values
void append_list_param(std::string& query, const std::string& key,
					   const std::vector<std::string>& values);

/// Append a comma-separated list of numeric coordinates or doubles
void append_double_list_param(std::string& query, const std::string& key,
							  const std::vector<double>& values);

/// Append a double parameter
void append_param(std::string& query, const std::string& key, double value);

/// Append an int parameter
void append_param(std::string& query, const std::string& key, int value);

/// Append a bool parameter (true/false)
void append_param(std::string& query, const std::string& key, bool value);

/// Append typed enum query parameters
inline void append_param(std::string& query, const std::string& key, TemperatureUnit value) {
	append_param(query, key, std::string(to_query_value(value)));
}
inline void append_param(std::string& query, const std::string& key, WindSpeedUnit value) {
	append_param(query, key, std::string(to_query_value(value)));
}
inline void append_param(std::string& query, const std::string& key, PrecipitationUnit value) {
	append_param(query, key, std::string(to_query_value(value)));
}
inline void append_param(std::string& query, const std::string& key, TimeFormat value) {
	append_param(query, key, std::string(to_query_value(value)));
}
inline void append_param(std::string& query, const std::string& key, CellSelection value) {
	append_param(query, key, std::string(to_query_value(value)));
}
inline void append_param(std::string& query, const std::string& key, LengthUnit value) {
	append_param(query, key, std::string(to_query_value(value)));
}
inline void append_param(std::string& query, const std::string& key, AirQualityDomain value) {
	append_param(query, key, std::string(to_query_value(value)));
}

// ===== Shared parameter mixins =====

/// Coordinate fields supporting both single-location and multi-coordinate batch queries.
/// When `latitudes` or `longitudes` is non-empty, comma-separated lists are serialized
/// instead of the scalar `latitude`/`longitude` values.
struct CoordinateParams {
	double latitude{0.0};
	double longitude{0.0};
	std::vector<double> latitudes;
	std::vector<double> longitudes;

	/// True when more than one coordinate is requested (response will be a JSON array).
	[[nodiscard]] bool is_multi_location() const noexcept {
		return latitudes.size() > 1 || longitudes.size() > 1;
	}
};

/// Unit overrides shared by forecast, archive, climate, and seasonal endpoints.
struct UnitParams {
	std::optional<std::string> temperature_unit;
	std::optional<std::string> wind_speed_unit;
	std::optional<std::string> precipitation_unit;
};

/// Time window, timezone, timestamp format, and grid-cell selection options.
struct TemporalParams {
	std::optional<std::string> timezone;
	std::optional<std::string> timeformat;
	std::optional<std::string> cell_selection;
	std::optional<std::string> start_date;
	std::optional<std::string> end_date;
};

// ===== Forecast, Historical Forecast & Ensemble =====

/// Shared fields for Forecast, Historical Forecast, Ensemble, and Previous Runs endpoints.
struct ForecastFields : CoordinateParams, UnitParams, TemporalParams {
	std::optional<std::vector<std::string>> hourly;
	std::optional<std::vector<std::string>> daily;
	std::optional<std::vector<std::string>> current;
	std::optional<std::vector<std::string>> minutely_15;
	std::optional<int> forecast_days;
	std::optional<int> past_days;
	std::optional<int> forecast_hours;
	std::optional<int> past_hours;
	std::optional<int> forecast_minutely_15;
	std::optional<int> past_minutely_15;
	std::optional<std::vector<std::string>> models;
	std::optional<double> tilt;	   ///< Solar panel tilt in degrees (0-90)
	std::optional<double> azimuth; ///< Solar panel azimuth in degrees (-180..180)
};

/// Parameters for Forecast (api.open-meteo.com/v1/forecast),
/// Historical Forecast (historical-forecast-api.open-meteo.com/v1/forecast),
/// and Ensemble (ensemble-api.open-meteo.com/v1/ensemble).
struct ForecastParams : ForecastFields {
	[[nodiscard]] std::string build_query_string() const;
};

/// Parameters for the Historical Forecast API
using HistoricalForecastParams = ForecastParams;

/// Parameters for the Ensemble API
using EnsembleParams = ForecastParams;

// ===== Historical & Satellite Radiation =====

/// Parameters for the Historical Weather API (archive-api.open-meteo.com/v1/archive)
/// and Satellite Radiation API (satellite-api.open-meteo.com/v1/archive).
struct HistoricalParams : CoordinateParams, UnitParams {
	std::string start_date; ///< Required YYYY-MM-DD
	std::string end_date;	///< Required YYYY-MM-DD
	std::optional<std::vector<std::string>> hourly;
	std::optional<std::vector<std::string>> daily;
	std::optional<std::vector<std::string>> models;
	std::optional<std::string> timezone;
	std::optional<std::string> timeformat;
	std::optional<std::string> cell_selection;
	std::optional<double> tilt;
	std::optional<double> azimuth;

	[[nodiscard]] std::string build_query_string() const;
};

/// Parameters for the Satellite Radiation API (satellite-api.open-meteo.com/v1/archive)
using SatelliteRadiationParams = HistoricalParams;

// ===== Previous Runs =====

/// Parameters for the Previous Runs API (previous-runs-api.open-meteo.com/v1/forecast).
/// Select forecast models via inherited `models` (`models=`) and lead-time offsets via
/// variable suffixes (for example `temperature_2m_previous_day1`).
struct PreviousRunsParams : ForecastFields {
	/// Optional override emitting `model_name=` when needed for non-standard proxies.
	std::optional<std::string> model_name;
	/// Optional override emitting `previous_day=` when needed for non-standard proxies.
	std::optional<int> previous_day;

	[[nodiscard]] std::string build_query_string() const;
};

// ===== Marine =====

/// Parameters for the Marine Weather API (marine-api.open-meteo.com/v1/marine)
struct MarineParams : CoordinateParams, TemporalParams {
	std::optional<std::vector<std::string>> hourly;
	std::optional<std::vector<std::string>> daily;
	std::optional<std::vector<std::string>> current;
	std::optional<std::vector<std::string>> models;
	std::optional<int> forecast_days;
	std::optional<int> past_days;
	std::optional<std::string> length_unit;

	[[nodiscard]] std::string build_query_string() const;
};

// ===== Air Quality =====

/// Parameters for the Air Quality API (air-quality-api.open-meteo.com/v1/air-quality)
struct AirQualityParams : CoordinateParams, TemporalParams {
	std::optional<std::vector<std::string>> hourly;
	std::optional<std::vector<std::string>> current;
	std::optional<std::string> domains; ///< "auto", "cams_europe", or "cams_global"
	std::optional<int> forecast_days;
	std::optional<int> past_days;

	[[nodiscard]] std::string build_query_string() const;
};

// ===== Climate =====

/// Parameters for the Climate Change API (climate-api.open-meteo.com/v1/climate)
struct ClimateParams : CoordinateParams, UnitParams {
	std::optional<std::vector<std::string>> daily;
	std::optional<std::string> start_date;
	std::optional<std::string> end_date;
	std::optional<std::vector<std::string>> models;
	std::optional<std::string> timeformat;
	std::optional<std::string> cell_selection;
	std::optional<bool> disable_bias_correction;

	[[nodiscard]] std::string build_query_string() const;
};

// ===== Seasonal =====

/// Parameters for the Seasonal Forecast API (seasonal-api.open-meteo.com/v1/seasonal).
///
/// Open-Meteo's Seasonal Forecast API exposes 6-hourly variables via the `hourly`
/// query parameter (returned in `SeasonalResponse::hourly`). `six_hourly` is
/// preserved as a compatibility alias and also serializes to `hourly=`.
struct SeasonalParams : CoordinateParams, UnitParams, TemporalParams {
	std::optional<std::vector<std::string>> six_hourly; ///< Compatibility alias for `hourly`
	std::optional<std::vector<std::string>> daily;
	std::optional<std::vector<std::string>> weekly;
	std::optional<std::vector<std::string>> monthly;
	std::optional<std::vector<std::string>> models;
	std::optional<int> forecast_days;
	std::optional<int> past_days;
	/// 6-hourly variables (wire: `hourly`)
	std::optional<std::vector<std::string>> hourly{}; // NOLINT(readability-redundant-member-init)

	[[nodiscard]] std::string build_query_string() const;
};

// ===== Flood =====

/// Parameters for the Flood API (flood-api.open-meteo.com/v1/flood)
struct FloodParams : CoordinateParams, TemporalParams {
	std::optional<std::vector<std::string>> daily;
	std::optional<std::vector<std::string>> models;
	std::optional<bool> ensemble;
	std::optional<int> forecast_days;
	std::optional<int> past_days;

	[[nodiscard]] std::string build_query_string() const;
};

// ===== Elevation =====

/// Parameters for the Elevation API (api.open-meteo.com/v1/elevation)
struct ElevationParams : CoordinateParams {
	[[nodiscard]] std::string build_query_string() const;
};

// ===== Geocoding =====

/// Parameters for the Geocoding API (geocoding-api.open-meteo.com/v1/search)
struct GeocodingParams {
	std::string name;
	std::optional<int> count;
	std::optional<std::string> language;
	std::optional<std::string> country_code; ///< ISO-3166-1 alpha-2 filter (wire: countryCode)
	std::optional<std::string> format;

	[[nodiscard]] std::string build_query_string() const;
};

} // namespace open_meteo
