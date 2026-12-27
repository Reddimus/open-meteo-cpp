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

/// Return InvalidRequest when `error` is boolean `true` with optional string `reason`.
[[nodiscard]] Result<void> check_api_error_fields(const glz::generic& error_val,
												  const glz::generic* reason_val);

/// Return InvalidRequest when `root` is an Open-Meteo `{"error": true, "reason": ...}` envelope.
[[nodiscard]] Result<void> check_api_error(const glz::generic& root);

/// Fallback error-envelope check for reflected decoders when JSON key escapes (`\u`) are present.
[[nodiscard]] Result<void> check_escaped_api_error(std::string_view body);

/// Decode a Glaze-reflected envelope, rejecting Open-Meteo error envelopes (including hybrid and
/// Unicode-escaped key forms) before committing `out`.
template <typename Envelope, typename T, typename ExtractFn>
[[nodiscard]] Result<void> read_reflected_response(std::string_view body, T& out,
												   ExtractFn&& extract) {
	Envelope env{};
	if (const Result<void> res = read_json_value(body, env); !res) {
		return res;
	}
	if (const Result<void> api_err = check_api_error_fields(env.error, &env.reason); !api_err) {
		return api_err;
	}
	if (const Result<void> esc_err = check_escaped_api_error(body); !esc_err) {
		return esc_err;
	}
	out = extract(std::move(env));
	return {};
}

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
	if (const Result<void> api_err = check_api_error(*root); !api_err) {
		return api_err;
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
		if (const Result<void> api_err = check_api_error(*root); !api_err) {
			return api_err;
		}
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
			if (const Result<void> api_err = check_api_error(elem); !api_err) {
				return api_err;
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
