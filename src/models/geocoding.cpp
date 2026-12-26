// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/geocoding.hpp"

#include <glaze/glaze.hpp>
#include <string_view>
#include <utility>
#include <vector>

#include "common_glaze_detail.hpp"

namespace open_meteo::detail {

struct GeocodingEnvelope {
	std::vector<GeocodingResult> results;
	double generationtime_ms{0.0};
	glz::generic error;
	glz::generic reason;
};

} // namespace open_meteo::detail

template <>
struct glz::meta<open_meteo::GeocodingResult> {
	using T = open_meteo::GeocodingResult;
	static constexpr auto value = // auto-ok: glz::object returns unspellable tuple
		object("id", &T::id, "name", &T::name, "latitude", &T::latitude, "longitude", &T::longitude,
			   "elevation", &T::elevation, "timezone", &T::timezone, "country", &T::country,
			   "country_code", &T::country_code, "feature_code", &T::feature_code, "admin1",
			   &T::admin1, "admin2", &T::admin2, "admin3", &T::admin3, "admin4", &T::admin4,
			   "population", &T::population, "postcodes", &T::postcodes);
};

template <>
struct glz::meta<open_meteo::detail::GeocodingEnvelope> {
	using T = open_meteo::detail::GeocodingEnvelope;
	static constexpr auto value = // auto-ok: glz::object returns unspellable tuple
		object("results", &T::results, "generationtime_ms", &T::generationtime_ms, "error",
			   &T::error, "reason", &T::reason);
};

namespace open_meteo {

Result<void> deserialize_geocoding_response(std::string_view body, GeocodingResponse& out) {
	return detail::read_reflected_response<detail::GeocodingEnvelope>(
		body, out, [](detail::GeocodingEnvelope&& env) {
			return GeocodingResponse{.results = std::move(env.results),
									 .generationtime_ms = env.generationtime_ms};
		});
}

} // namespace open_meteo
