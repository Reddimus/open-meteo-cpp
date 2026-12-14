// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/error.hpp"
#include "open_meteo/models/elevation.hpp"
#include "open_meteo/models/geocoding.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
	if (size > 1024U * 1024U) {
		return 0;
	}
	const std::string_view input(reinterpret_cast<const char*>(data), size);

	open_meteo::ElevationResponse elevation{};
	(void)open_meteo::deserialize_elevation_response(input, elevation);

	open_meteo::GeocodingResponse geocoding{};
	(void)open_meteo::deserialize_geocoding_response(input, geocoding);

	constexpr std::array<int, 6> kStatuses = {400, 404, 429, 500, 503, 200};
	const int status = size == 0 ? 400 : kStatuses[data[0] % kStatuses.size()];
	const std::string body(input);
	const open_meteo::Error err = open_meteo::Error::from_response(status, body);
	(void)err.message.size();

	return 0;
}
