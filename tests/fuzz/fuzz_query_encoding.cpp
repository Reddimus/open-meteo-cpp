// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/params.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace {

bool is_hex(char c) noexcept {
	return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
}

void assert_valid_query(std::string_view query) {
	if (query.empty()) {
		return;
	}
	if (query.front() != '?') {
		std::abort();
	}
	for (std::size_t i = 0; i < query.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(query[i]);
		if (c <= 0x20 || c == '#' || c >= 0x7F) {
			std::abort();
		}
		if (c == '%') {
			if (i + 2 >= query.size() || !is_hex(query[i + 1]) || !is_hex(query[i + 2])) {
				std::abort();
			}
			i += 2;
		}
	}
}

std::string consume_string(const std::uint8_t*& cur, std::size_t& rem, std::size_t max_len) {
	if (rem == 0) {
		return {};
	}
	const std::size_t len = std::min<std::size_t>(cur[0] % (max_len + 1), rem - 1);
	++cur;
	--rem;
	std::string out(reinterpret_cast<const char*>(cur), len);
	cur += len;
	rem -= len;
	return out;
}

double consume_double(const std::uint8_t*& cur, std::size_t& rem) {
	if (rem < sizeof(double)) {
		return 0.0;
	}
	double value = 0.0;
	std::memcpy(&value, cur, sizeof(double));
	cur += sizeof(double);
	rem -= sizeof(double);
	return value;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
	if (size > 65536U) {
		return 0;
	}
	const std::uint8_t* cur = data;
	std::size_t rem = size;

	const std::string key = consume_string(cur, rem, 32);
	const std::string val = consume_string(cur, rem, 64);
	const std::string extra = consume_string(cur, rem, 48);

	std::string raw_query;
	open_meteo::append_param(raw_query, key, val);
	open_meteo::append_list_param(raw_query, key, {val, extra});
	assert_valid_query(raw_query);

	open_meteo::ForecastParams forecast;
	forecast.latitude = consume_double(cur, rem);
	forecast.longitude = consume_double(cur, rem);
	if (rem > 0) {
		const std::uint8_t flags = cur[0];
		++cur;
		--rem;
		if ((flags & 1U) != 0U) {
			forecast.latitudes = {forecast.latitude, consume_double(cur, rem)};
			forecast.longitudes = {forecast.longitude, consume_double(cur, rem)};
		}
	}
	forecast.hourly = std::vector<std::string>{val, extra};
	forecast.models = std::vector<std::string>{key};
	forecast.timezone = val;
	forecast.timeformat = extra;
	assert_valid_query(forecast.build_query_string());

	open_meteo::PreviousRunsParams prev;
	prev.latitude = forecast.latitude;
	prev.longitude = forecast.longitude;
	prev.models = std::vector<std::string>{val};
	if (!extra.empty()) {
		prev.model_name = extra;
	}
	assert_valid_query(prev.build_query_string());

	open_meteo::AirQualityParams aq;
	aq.latitude = forecast.latitude;
	aq.longitude = forecast.longitude;
	aq.domains = val;
	aq.hourly = std::vector<std::string>{extra};
	assert_valid_query(aq.build_query_string());

	open_meteo::GeocodingParams geo;
	geo.name = val;
	geo.language = key;
	geo.country_code = extra;
	assert_valid_query(geo.build_query_string());

	return 0;
}
