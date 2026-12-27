// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/client.hpp"

#include <cmath>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace open_meteo {

namespace {

Result<std::string> body_or_error(Result<HttpResponse>&& http_result) {
	if (!http_result) {
		return std::unexpected(http_result.error());
	}
	if (http_result->status_code != 200) {
		return std::unexpected(Error::from_response(http_result->status_code, http_result->body));
	}
	return std::move(http_result->body);
}

std::string_view extract_url_path(std::string_view full_url) {
	const std::size_t scheme_end = full_url.find("://");
	if (scheme_end == std::string_view::npos) {
		return full_url;
	}
	const std::size_t path_start = full_url.find('/', scheme_end + 3);
	return path_start == std::string_view::npos ? std::string_view{} : full_url.substr(path_start);
}

Result<void> validate_coord_pair(double lat, double lon) {
	if (!std::isfinite(lat) || lat < -90.0 || lat > 90.0) {
		return std::unexpected(Error::invalid_request("Latitude must be finite and in [-90, 90]"));
	}
	if (!std::isfinite(lon) || lon < -180.0 || lon > 180.0) {
		return std::unexpected(
			Error::invalid_request("Longitude must be finite and in [-180, 180]"));
	}
	return {};
}

Result<void> validate_coordinates(const CoordinateParams& coords, bool allow_multi) {
	// The query builder falls back to the scalar independently on each axis.
	const std::span<const double> latitudes =
		coords.latitudes.empty() ? std::span{&coords.latitude, 1U} : std::span{coords.latitudes};
	const std::span<const double> longitudes =
		coords.longitudes.empty() ? std::span{&coords.longitude, 1U} : std::span{coords.longitudes};
	if (latitudes.size() != longitudes.size()) {
		return std::unexpected(
			Error::invalid_request("latitudes and longitudes must have the same number of items"));
	}
	if (!allow_multi && latitudes.size() > 1) {
		return std::unexpected(
			Error::invalid_request("Multiple coordinates require the *_batch() method"));
	}
	for (std::size_t i = 0; i < latitudes.size(); ++i) {
		const Result<void> ok = validate_coord_pair(latitudes[i], longitudes[i]);
		if (!ok) {
			return ok;
		}
	}
	return {};
}

Result<void> validate_optional_finite(const std::optional<double>& value, const char* name) {
	if (value && !std::isfinite(*value)) {
		return std::unexpected(Error::invalid_request(std::string(name) + " must be finite"));
	}
	return {};
}

template <typename Params>
Result<void> validate_params([[maybe_unused]] const Params& params,
							 [[maybe_unused]] bool allow_multi) {
	if constexpr (std::is_base_of_v<CoordinateParams, Params>) {
		if (const Result<void> ok = validate_coordinates(params, allow_multi); !ok) {
			return ok;
		}
	}
	if constexpr (std::is_base_of_v<ForecastFields, Params> ||
				  std::is_same_v<Params, HistoricalParams>) {
		if (const Result<void> ok = validate_optional_finite(params.tilt, "tilt"); !ok) {
			return ok;
		}
		if (const Result<void> ok = validate_optional_finite(params.azimuth, "azimuth"); !ok) {
			return ok;
		}
	}
	return {};
}

} // namespace

// ===== Client Impl =====

struct OpenMeteoClient::Impl {
	Config config;
	HttpClient http;
	RateLimiter rate_limiter;
	RetryPolicy retry_policy;

	explicit Impl(Config cfg)
		: config(std::move(cfg)), http(config.http), rate_limiter(config.rate_limit),
		  retry_policy(config.retry) {}

	[[nodiscard]] std::string resolve(std::string_view base_url) const {
		if (config.base_url_override && !config.base_url_override->empty()) {
			std::string prefix = *config.base_url_override;
			while (!prefix.empty() && prefix.back() == '/') {
				prefix.pop_back();
			}
			prefix += extract_url_path(base_url);
			return prefix;
		}
		std::string url(base_url);
		if (config.use_customer_endpoints) {
			constexpr std::string_view kHttpsPrefix = "https://";
			constexpr std::string_view kCustomerPrefix = "https://customer-";
			if (url.starts_with(kHttpsPrefix) && !url.starts_with(kCustomerPrefix)) {
				url.insert(kHttpsPrefix.size(), "customer-");
			}
		}
		return url;
	}

	[[nodiscard]] Result<HttpResponse> perform_get(const std::string& full_url) {
		return with_retry(
			[&] {
				if (!rate_limiter.acquire()) {
					return Result<HttpResponse>{
						std::unexpected(Error::rate_limited("Rate-limit wait exceeded"))};
				}
				return http.get(full_url);
			},
			retry_policy);
	}

	template <typename Response, typename Params, typename ParseFn>
	[[nodiscard]] Result<Response> fetch(std::string_view base_url, const Params& params,
										 ParseFn&& parse) {
		constexpr bool kAllowMulti = std::is_same_v<Params, ElevationParams> ||
									 std::is_same_v<Response, std::vector<WeatherResponse>> ||
									 std::is_same_v<Response, std::vector<SeasonalResponse>>;
		if (const Result<void> valid = validate_params(params, kAllowMulti); !valid) {
			return std::unexpected(valid.error());
		}
		const std::string full_url = resolve(base_url) + params.build_query_string();
		Result<std::string> body = body_or_error(perform_get(full_url));
		if (!body) {
			return std::unexpected(body.error());
		}
		Response response{};
		Result<void> status = parse(*body, response);
		if (!status) {
			return std::unexpected(status.error());
		}
		return response;
	}
	template <typename Response, typename Params, typename ParseFn>
	[[nodiscard]] static Result<Response> execute(Impl* impl, std::string_view base_url,
												  const Params& params, ParseFn&& parse) {
		if (impl == nullptr) {
			return std::unexpected(Error::network("Client not initialized"));
		}
		return impl->fetch<Response>(base_url, params, std::forward<ParseFn>(parse));
	}
};

OpenMeteoClient::OpenMeteoClient(Config config)
	: impl_(std::make_unique<Impl>(std::move(config))) {}

OpenMeteoClient::~OpenMeteoClient() = default;
OpenMeteoClient::OpenMeteoClient(OpenMeteoClient&&) noexcept = default;
OpenMeteoClient& OpenMeteoClient::operator=(OpenMeteoClient&&) noexcept = default;

HttpClient& OpenMeteoClient::http_client() {
	if (!impl_) {
		throw std::logic_error("Moved-from OpenMeteoClient");
	}
	return impl_->http;
}

const HttpClient& OpenMeteoClient::http_client() const {
	if (!impl_) {
		throw std::logic_error("Moved-from OpenMeteoClient");
	}
	return impl_->http;
}

std::string OpenMeteoClient::resolve_endpoint_url(std::string_view base_url) const {
	return resolve_url(base_url);
}

std::string OpenMeteoClient::resolve_url(std::string_view base_url) const {
	return impl_ ? impl_->resolve(base_url) : std::string(base_url);
}

Result<HttpResponse> OpenMeteoClient::do_get(const std::string& full_url) {
	if (!impl_) {
		return std::unexpected(Error::network("Client not initialized"));
	}
	return impl_->perform_get(full_url);
}

// ===== Endpoint implementations =====

Result<ForecastResponse> OpenMeteoClient::get_forecast(const ForecastParams& params) {
	return Impl::execute<ForecastResponse>(impl_.get(), url::kForecast, params,
										   deserialize_weather_response);
}

Result<std::vector<ForecastResponse>>
OpenMeteoClient::get_forecast_batch(const ForecastParams& params) {
	return Impl::execute<std::vector<ForecastResponse>>(impl_.get(), url::kForecast, params,
														deserialize_weather_responses);
}

Result<HistoricalWeatherResponse> OpenMeteoClient::get_historical(const HistoricalParams& params) {
	return Impl::execute<HistoricalWeatherResponse>(impl_.get(), url::kHistorical, params,
													deserialize_weather_response);
}

Result<std::vector<HistoricalWeatherResponse>>
OpenMeteoClient::get_historical_batch(const HistoricalParams& params) {
	return Impl::execute<std::vector<HistoricalWeatherResponse>>(
		impl_.get(), url::kHistorical, params, deserialize_weather_responses);
}

Result<HistoricalForecastResponse>
OpenMeteoClient::get_historical_forecast(const HistoricalForecastParams& params) {
	return Impl::execute<HistoricalForecastResponse>(impl_.get(), url::kHistoricalForecast, params,
													 deserialize_weather_response);
}

Result<std::vector<HistoricalForecastResponse>>
OpenMeteoClient::get_historical_forecast_batch(const HistoricalForecastParams& params) {
	return Impl::execute<std::vector<HistoricalForecastResponse>>(
		impl_.get(), url::kHistoricalForecast, params, deserialize_weather_responses);
}

Result<PreviousRunsResponse> OpenMeteoClient::get_previous_runs(const PreviousRunsParams& params) {
	return Impl::execute<PreviousRunsResponse>(impl_.get(), url::kPreviousRuns, params,
											   deserialize_weather_response);
}

Result<std::vector<PreviousRunsResponse>>
OpenMeteoClient::get_previous_runs_batch(const PreviousRunsParams& params) {
	return Impl::execute<std::vector<PreviousRunsResponse>>(impl_.get(), url::kPreviousRuns, params,
															deserialize_weather_responses);
}

Result<WeatherResponse>
OpenMeteoClient::get_satellite_radiation(const SatelliteRadiationParams& params) {
	return Impl::execute<WeatherResponse>(impl_.get(), url::kSatelliteRadiation, params,
										  deserialize_weather_response);
}

Result<std::vector<WeatherResponse>>
OpenMeteoClient::get_satellite_radiation_batch(const SatelliteRadiationParams& params) {
	return Impl::execute<std::vector<WeatherResponse>>(impl_.get(), url::kSatelliteRadiation,
													   params, deserialize_weather_responses);
}

Result<EnsembleResponse> OpenMeteoClient::get_ensemble(const EnsembleParams& params) {
	return Impl::execute<EnsembleResponse>(impl_.get(), url::kEnsemble, params,
										   deserialize_weather_response);
}

Result<std::vector<EnsembleResponse>>
OpenMeteoClient::get_ensemble_batch(const EnsembleParams& params) {
	return Impl::execute<std::vector<EnsembleResponse>>(impl_.get(), url::kEnsemble, params,
														deserialize_weather_responses);
}

Result<MarineResponse> OpenMeteoClient::get_marine(const MarineParams& params) {
	return Impl::execute<MarineResponse>(impl_.get(), url::kMarine, params,
										 deserialize_weather_response);
}

Result<std::vector<MarineResponse>> OpenMeteoClient::get_marine_batch(const MarineParams& params) {
	return Impl::execute<std::vector<MarineResponse>>(impl_.get(), url::kMarine, params,
													  deserialize_weather_responses);
}

Result<AirQualityResponse> OpenMeteoClient::get_air_quality(const AirQualityParams& params) {
	return Impl::execute<AirQualityResponse>(impl_.get(), url::kAirQuality, params,
											 deserialize_weather_response);
}

Result<std::vector<AirQualityResponse>>
OpenMeteoClient::get_air_quality_batch(const AirQualityParams& params) {
	return Impl::execute<std::vector<AirQualityResponse>>(impl_.get(), url::kAirQuality, params,
														  deserialize_weather_responses);
}

Result<ClimateResponse> OpenMeteoClient::get_climate(const ClimateParams& params) {
	return Impl::execute<ClimateResponse>(impl_.get(), url::kClimate, params,
										  deserialize_weather_response);
}

Result<std::vector<ClimateResponse>>
OpenMeteoClient::get_climate_batch(const ClimateParams& params) {
	return Impl::execute<std::vector<ClimateResponse>>(impl_.get(), url::kClimate, params,
													   deserialize_weather_responses);
}

Result<SeasonalResponse> OpenMeteoClient::get_seasonal(const SeasonalParams& params) {
	return Impl::execute<SeasonalResponse>(impl_.get(), url::kSeasonal, params,
										   deserialize_seasonal_response);
}

Result<std::vector<SeasonalResponse>>
OpenMeteoClient::get_seasonal_batch(const SeasonalParams& params) {
	return Impl::execute<std::vector<SeasonalResponse>>(impl_.get(), url::kSeasonal, params,
														deserialize_seasonal_responses);
}

Result<FloodResponse> OpenMeteoClient::get_flood(const FloodParams& params) {
	return Impl::execute<FloodResponse>(impl_.get(), url::kFlood, params,
										deserialize_weather_response);
}

Result<std::vector<FloodResponse>> OpenMeteoClient::get_flood_batch(const FloodParams& params) {
	return Impl::execute<std::vector<FloodResponse>>(impl_.get(), url::kFlood, params,
													 deserialize_weather_responses);
}

Result<ElevationResponse> OpenMeteoClient::get_elevation(const ElevationParams& params) {
	return Impl::execute<ElevationResponse>(impl_.get(), url::kElevation, params,
											deserialize_elevation_response);
}

Result<GeocodingResponse> OpenMeteoClient::get_geocoding(const GeocodingParams& params) {
	return Impl::execute<GeocodingResponse>(impl_.get(), url::kGeocoding, params,
											deserialize_geocoding_response);
}

} // namespace open_meteo
