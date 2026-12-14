// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/geocoding.hpp"

#include <glaze/glaze.hpp>
#include <string_view>

#include "../json.hpp"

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
struct glz::meta<open_meteo::GeocodingResponse> {
	using T = open_meteo::GeocodingResponse;
	static constexpr auto value = // auto-ok: glz::object returns unspellable tuple
		object("results", &T::results, "generationtime_ms", &T::generationtime_ms);
};

namespace open_meteo {

Result<void> deserialize_geocoding_response(std::string_view body, GeocodingResponse& out) {
	return detail::read_json_value(body, out);
}

} // namespace open_meteo
