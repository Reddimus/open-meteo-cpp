// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

/// @file common_glaze_detail.hpp
/// @brief Internal Glaze helpers shared across model translation units
///
/// NOT a public API. Lives under `src/models/` (NOT under `include/`) so it
/// is never installed into downstream consumers.

#include "open_meteo/models/common.hpp"

#include <glaze/glaze.hpp>
#include <glaze/json/generic.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../json.hpp"

namespace open_meteo::detail {

/// Parse raw JSON text into a glz::generic tree with strict trailing validation.
[[nodiscard]] Result<glz::generic> parse_generic_json(std::string_view body);

/// Populate a Location's scalar fields from a glz::generic root object.
void populate_location(const glz::generic& root, Location& loc);

/// Populate a WeatherResponse (location + standard timeseries blocks) from a glz::generic object.
void populate_weather(const glz::generic& root, WeatherResponse& out);

/// Extract a (possibly absent) timeseries block by key from a generic root.
[[nodiscard]] std::optional<TimeseriesData> grab_timeseries(const glz::generic& root,
															const char* key);

/// Extract a (possibly absent) units map by key from a generic root.
[[nodiscard]] std::optional<std::unordered_map<std::string, std::string>>
grab_units_map(const glz::generic& root, const char* key);

/// Parse a single JSON object into `out` via `populate`, replacing `out` on success.
template <typename T, typename PopulateFn>
[[nodiscard]] Result<void> deserialize_object(std::string_view body, T& out,
											  PopulateFn&& populate) {
	Result<glz::generic> root = parse_generic_json(body);
	if (!root) {
		return std::unexpected(root.error());
	}
	if (!root->is_object()) {
		return std::unexpected(Error::parse("Expected a JSON object"));
	}
	T parsed{};
	populate(*root, parsed);
	out = std::move(parsed);
	return {};
}

/// Parse a JSON array of objects (or a single JSON object normalized to 1 element) into `out`.
template <typename T, typename PopulateFn>
[[nodiscard]] Result<void> deserialize_object_or_array(std::string_view body, std::vector<T>& out,
													   PopulateFn&& populate) {
	Result<glz::generic> root = parse_generic_json(body);
	if (!root) {
		return std::unexpected(root.error());
	}
	std::vector<T> parsed;
	if (root->is_object()) {
		T item{};
		populate(*root, item);
		parsed.push_back(std::move(item));
	} else if (root->is_array()) {
		const glz::generic::array_t& arr = root->get_array();
		parsed.reserve(arr.size());
		for (const glz::generic& elem : arr) {
			if (!elem.is_object()) {
				return std::unexpected(Error::parse("Expected JSON object in response array"));
			}
			T item{};
			populate(elem, item);
			parsed.push_back(std::move(item));
		}
	} else {
		return std::unexpected(Error::parse("Expected a JSON object or array"));
	}
	out = std::move(parsed);
	return {};
}

} // namespace open_meteo::detail
