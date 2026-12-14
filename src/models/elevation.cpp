// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/elevation.hpp"

#include <glaze/glaze.hpp>
#include <string_view>

#include "../json.hpp"

template <>
struct glz::meta<open_meteo::ElevationResponse> {
	using T = open_meteo::ElevationResponse;
	static constexpr auto value = object("elevation", &T::elevation); // auto-ok: glz::object
};

namespace open_meteo {

Result<void> deserialize_elevation_response(std::string_view body, ElevationResponse& out) {
	return detail::read_json_value(body, out);
}

} // namespace open_meteo
