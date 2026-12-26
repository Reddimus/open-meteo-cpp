// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/elevation.hpp"

#include <glaze/glaze.hpp>
#include <string_view>
#include <utility>
#include <vector>

#include "common_glaze_detail.hpp"

namespace open_meteo::detail {

struct ElevationEnvelope {
	std::vector<double> elevation;
	glz::generic error;
	glz::generic reason;
};

} // namespace open_meteo::detail

template <>
struct glz::meta<open_meteo::detail::ElevationEnvelope> {
	using T = open_meteo::detail::ElevationEnvelope;
	static constexpr auto value = // auto-ok: glz::object returns unspellable tuple
		object("elevation", &T::elevation, "error", &T::error, "reason", &T::reason);
};

namespace open_meteo {

Result<void> deserialize_elevation_response(std::string_view body, ElevationResponse& out) {
	return detail::read_reflected_response<detail::ElevationEnvelope>(
		body, out, [](detail::ElevationEnvelope&& env) {
			return ElevationResponse{.elevation = std::move(env.elevation)};
		});
}

} // namespace open_meteo
