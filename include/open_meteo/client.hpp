// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

/// @file client.hpp
/// @brief Complete REST API client for Open-Meteo
///
/// Provides typed methods for all 12 core Open-Meteo API families (plus
/// Satellite Radiation and multi-coordinate batch helpers).
/// Uses Pimpl pattern for ABI stability. Move-only, non-copyable.

#include "open_meteo/error.hpp"
#include "open_meteo/http_client.hpp"
#include "open_meteo/models/air_quality.hpp"
#include "open_meteo/models/climate.hpp"
#include "open_meteo/models/elevation.hpp"
#include "open_meteo/models/ensemble.hpp"
#include "open_meteo/models/flood.hpp"
#include "open_meteo/models/forecast.hpp"
#include "open_meteo/models/geocoding.hpp"
#include "open_meteo/models/historical.hpp"
#include "open_meteo/models/marine.hpp"
#include "open_meteo/models/params.hpp"
#include "open_meteo/models/seasonal.hpp"
#include "open_meteo/rate_limit.hpp"
#include "open_meteo/retry.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace open_meteo {

// ===== Base URLs =====

namespace url {

inline constexpr std::string_view kForecast = "https://api.open-meteo.com/v1/forecast";
inline constexpr std::string_view kHistorical = "https://archive-api.open-meteo.com/v1/archive";
inline constexpr std::string_view kHistoricalForecast =
	"https://historical-forecast-api.open-meteo.com/v1/forecast";
inline constexpr std::string_view kPreviousRuns =
	"https://previous-runs-api.open-meteo.com/v1/forecast";
inline constexpr std::string_view kEnsemble = "https://ensemble-api.open-meteo.com/v1/ensemble";
inline constexpr std::string_view kMarine = "https://marine-api.open-meteo.com/v1/marine";
inline constexpr std::string_view kAirQuality =
	"https://air-quality-api.open-meteo.com/v1/air-quality";
inline constexpr std::string_view kClimate = "https://climate-api.open-meteo.com/v1/climate";
inline constexpr std::string_view kSeasonal = "https://seasonal-api.open-meteo.com/v1/seasonal";
inline constexpr std::string_view kFlood = "https://flood-api.open-meteo.com/v1/flood";
inline constexpr std::string_view kElevation = "https://api.open-meteo.com/v1/elevation";
inline constexpr std::string_view kGeocoding = "https://geocoding-api.open-meteo.com/v1/search";
inline constexpr std::string_view kSatelliteRadiation =
	"https://satellite-api.open-meteo.com/v1/archive";

} // namespace url

// ===== Client =====

/// Complete Open-Meteo API client
///
/// Provides typed single-location and multi-coordinate batch methods for
/// Open-Meteo endpoints with token-bucket rate limiting, bounded retries,
/// commercial customer-subdomain routing, and optional self-hosted override.
///
/// @note Thread Safety: NOT thread-safe. Create one client per thread or
/// protect access with a mutex.
class OpenMeteoClient {
public:
	/// Client configuration
	struct Config {
		HttpClientConfig http{};
		RateLimiter::Config rate_limit{};
		RetryPolicy retry{};
		bool use_customer_endpoints{false}; ///< Prepend "customer-" to API subdomains
		/// Optional scheme+host override (e.g. "http://127.0.0.1:8080") for self-hosted
		/// Open-Meteo deployments or local loopback testing.
		std::optional<std::string> base_url_override{std::nullopt};
	};

	explicit OpenMeteoClient(Config config);
	~OpenMeteoClient();

	OpenMeteoClient(OpenMeteoClient&&) noexcept;
	OpenMeteoClient& operator=(OpenMeteoClient&&) noexcept;

	// Non-copyable
	OpenMeteoClient(const OpenMeteoClient&) = delete;
	OpenMeteoClient& operator=(const OpenMeteoClient&) = delete;

	// ===== Forecast API =====

	/// Get weather forecast for a single location
	[[nodiscard]] Result<ForecastResponse> get_forecast(const ForecastParams& params);

	/// Get weather forecasts for multiple coordinates (JSON array response)
	[[nodiscard]] Result<std::vector<ForecastResponse>>
	get_forecast_batch(const ForecastParams& params);

	// ===== Historical API =====

	/// Get historical weather data from the archive
	[[nodiscard]] Result<HistoricalWeatherResponse> get_historical(const HistoricalParams& params);

	/// Get historical weather archive data for multiple coordinates
	[[nodiscard]] Result<std::vector<HistoricalWeatherResponse>>
	get_historical_batch(const HistoricalParams& params);

	/// Get historical forecast model data
	[[nodiscard]] Result<HistoricalForecastResponse>
	get_historical_forecast(const HistoricalForecastParams& params);

	/// Get historical forecast model data for multiple coordinates
	[[nodiscard]] Result<std::vector<HistoricalForecastResponse>>
	get_historical_forecast_batch(const HistoricalForecastParams& params);

	/// Get data from previous model runs
	[[nodiscard]] Result<PreviousRunsResponse> get_previous_runs(const PreviousRunsParams& params);

	/// Get previous model runs data for multiple coordinates
	[[nodiscard]] Result<std::vector<PreviousRunsResponse>>
	get_previous_runs_batch(const PreviousRunsParams& params);

	/// Get geostationary satellite solar radiation archive data
	[[nodiscard]] Result<WeatherResponse>
	get_satellite_radiation(const SatelliteRadiationParams& params);

	/// Get satellite solar radiation archive data for multiple coordinates
	[[nodiscard]] Result<std::vector<WeatherResponse>>
	get_satellite_radiation_batch(const SatelliteRadiationParams& params);

	// ===== Ensemble API =====

	/// Get ensemble model forecast
	[[nodiscard]] Result<EnsembleResponse> get_ensemble(const EnsembleParams& params);

	/// Get ensemble model forecasts for multiple coordinates
	[[nodiscard]] Result<std::vector<EnsembleResponse>>
	get_ensemble_batch(const EnsembleParams& params);

	// ===== Marine API =====

	/// Get marine weather forecast
	[[nodiscard]] Result<MarineResponse> get_marine(const MarineParams& params);

	/// Get marine weather forecasts for multiple coordinates
	[[nodiscard]] Result<std::vector<MarineResponse>> get_marine_batch(const MarineParams& params);

	// ===== Air Quality API =====

	/// Get air quality data
	[[nodiscard]] Result<AirQualityResponse> get_air_quality(const AirQualityParams& params);

	/// Get air quality data for multiple coordinates
	[[nodiscard]] Result<std::vector<AirQualityResponse>>
	get_air_quality_batch(const AirQualityParams& params);

	// ===== Climate API =====

	/// Get climate change projection data
	[[nodiscard]] Result<ClimateResponse> get_climate(const ClimateParams& params);

	/// Get climate change projection data for multiple coordinates
	[[nodiscard]] Result<std::vector<ClimateResponse>>
	get_climate_batch(const ClimateParams& params);

	// ===== Seasonal API =====

	/// Get seasonal forecast
	[[nodiscard]] Result<SeasonalResponse> get_seasonal(const SeasonalParams& params);

	/// Get seasonal forecasts for multiple coordinates
	[[nodiscard]] Result<std::vector<SeasonalResponse>>
	get_seasonal_batch(const SeasonalParams& params);

	// ===== Flood API =====

	/// Get flood forecast
	[[nodiscard]] Result<FloodResponse> get_flood(const FloodParams& params);

	/// Get flood forecasts for multiple coordinates
	[[nodiscard]] Result<std::vector<FloodResponse>> get_flood_batch(const FloodParams& params);

	// ===== Elevation API =====

	/// Get elevation for one or more coordinates
	[[nodiscard]] Result<ElevationResponse> get_elevation(const ElevationParams& params);

	// ===== Geocoding API =====

	/// Search for locations by name
	[[nodiscard]] Result<GeocodingResponse> get_geocoding(const GeocodingParams& params);

	// ===== Accessors =====

	/// Resolve an endpoint base URL according to customer/override configuration.
	[[nodiscard]] std::string resolve_endpoint_url(std::string_view base_url) const;

	/// Access the transport; throws std::logic_error on a moved-from client.
	[[nodiscard]] HttpClient& http_client();
	[[nodiscard]] const HttpClient& http_client() const;

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;

	/// Resolve the base URL for an endpoint, handling override and customer switching
	[[nodiscard]] std::string resolve_url(std::string_view base_url) const;

	/// Perform a GET request with rate limiting and retry
	[[nodiscard]] Result<HttpResponse> do_get(const std::string& full_url);
};

} // namespace open_meteo
