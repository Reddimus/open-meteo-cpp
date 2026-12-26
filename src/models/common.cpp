// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/common.hpp"

#include <cmath>
#include <cstdint>
#include <glaze/glaze.hpp>
#include <glaze/json/generic.hpp>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../json.hpp"
#include "common_glaze_detail.hpp"

namespace open_meteo {

// Variable names are dynamic; parse each response once into a generic tree.

namespace {

// Strict IEEE-754 bounds for UB-free double -> int64_t conversion.
// 2^63 (9223372036854775808.0) is exact in double; any finite value strictly
// below it and >= -2^63 converts to int64_t without overflow.
constexpr double kInt64MinDouble = -9223372036854775808.0;
constexpr double kInt64MaxExclusiveDouble = 9223372036854775808.0;

std::optional<std::int64_t> to_safe_int64(double value) noexcept {
	if (!std::isfinite(value) || value < kInt64MinDouble || value >= kInt64MaxExclusiveDouble) {
		return std::nullopt;
	}
	return static_cast<std::int64_t>(value);
}

void read_double_field(const glz::generic::object_t& obj, const char* key, double& target) {
	const glz::generic::object_t::const_iterator it = obj.find(key);
	if (it != obj.end() && it->second.is_number()) {
		target = it->second.get<double>();
	}
}

void read_string_field(const glz::generic::object_t& obj, const char* key, std::string& target) {
	const glz::generic::object_t::const_iterator it = obj.find(key);
	if (it != obj.end() && it->second.is_string()) {
		target = it->second.get<std::string>();
	}
}

void append_time_value(const glz::generic& elem, TimeseriesData& ts, bool track_unix) {
	if (elem.is_number()) {
		const std::optional<std::int64_t> parsed = to_safe_int64(elem.get<double>());
		if (parsed) {
			ts.unix_time.push_back(*parsed);
			ts.time.push_back(std::to_string(*parsed));
			return;
		}
	}
	if (elem.is_string()) {
		ts.time.push_back(elem.get<std::string>());
	} else {
		ts.time.emplace_back();
	}
	if (track_unix) {
		ts.unix_time.push_back(0);
	}
}

void populate_scalar_current(const glz::generic::object_t& obj, const glz::generic& time_val,
							 TimeseriesData& ts) {
	append_time_value(time_val, ts, false);
	for (const auto& [key, value] : obj) {
		if (key == "time") {
			continue;
		}
		if (value.is_number()) {
			ts.values[key] = {value.get<double>()};
		} else if (value.is_null()) {
			ts.values[key] = {std::numeric_limits<double>::quiet_NaN()};
		} else if (value.is_string()) {
			ts.string_values[key] = {value.get<std::string>()};
		}
	}
}

void populate_variable_array(const std::string& key, const glz::generic::array_t& arr,
							 TimeseriesData& ts) {
	if (arr.empty()) {
		ts.values[key] = {};
		return;
	}

	bool is_string_array = false;
	for (const glz::generic& elem : arr) {
		if (!elem.is_null()) {
			is_string_array = elem.is_string();
			break;
		}
	}

	if (is_string_array) {
		std::vector<std::string>& str_vec = ts.string_values[key];
		str_vec.reserve(arr.size());
		for (const glz::generic& elem : arr) {
			if (elem.is_string()) {
				str_vec.push_back(elem.get<std::string>());
			} else {
				str_vec.emplace_back();
			}
		}
		return;
	}

	std::vector<double>& num_vec = ts.values[key];
	num_vec.reserve(arr.size());
	for (const glz::generic& elem : arr) {
		if (elem.is_number()) {
			num_vec.push_back(elem.get<double>());
		} else {
			num_vec.push_back(std::numeric_limits<double>::quiet_NaN());
		}
	}
}

void populate_timeseries_from_generic(const glz::generic& node, TimeseriesData& ts) {
	if (!node.is_object()) {
		return;
	}
	const glz::generic::object_t& obj = node.get_object();
	const glz::generic::object_t::const_iterator time_it = obj.find("time");
	if (time_it != obj.end() && (time_it->second.is_string() || time_it->second.is_number())) {
		populate_scalar_current(obj, time_it->second, ts);
		return;
	}

	if (time_it != obj.end() && time_it->second.is_array()) {
		const glz::generic::array_t& time_arr = time_it->second.get_array();
		ts.time.reserve(time_arr.size());
		bool any_numeric = false;
		for (const glz::generic& elem : time_arr) {
			if (elem.is_number() && to_safe_int64(elem.get<double>()).has_value()) {
				any_numeric = true;
				break;
			}
		}
		if (any_numeric) {
			ts.unix_time.reserve(time_arr.size());
		}
		for (const glz::generic& elem : time_arr) {
			append_time_value(elem, ts, any_numeric);
		}
	}

	for (const auto& [key, val] : obj) {
		if (key != "time" && val.is_array()) {
			populate_variable_array(key, val.get_array(), ts);
		}
	}
}

const glz::generic::object_t* find_child_object(const glz::generic& root, const char* key) {
	if (!root.is_object()) {
		return nullptr;
	}
	const glz::generic::object_t& obj = root.get_object();
	const glz::generic::object_t::const_iterator it = obj.find(key);
	if (it == obj.end() || !it->second.is_object()) {
		return nullptr;
	}
	return &it->second.get_object();
}

std::optional<TimeseriesData> extract_timeseries(const glz::generic& root, const char* key) {
	if (!root.is_object()) {
		return std::nullopt;
	}
	const glz::generic::object_t& obj = root.get_object();
	const glz::generic::object_t::const_iterator it = obj.find(key);
	if (it == obj.end() || !it->second.is_object()) {
		return std::nullopt;
	}
	TimeseriesData ts;
	populate_timeseries_from_generic(it->second, ts);
	return ts;
}

std::optional<std::unordered_map<std::string, std::string>>
extract_units_map(const glz::generic& root, const char* key) {
	const glz::generic::object_t* child = find_child_object(root, key);
	if (child == nullptr) {
		return std::nullopt;
	}
	std::unordered_map<std::string, std::string> units;
	for (const auto& [unit_key, val] : *child) {
		if (val.is_string()) {
			units[unit_key] = val.get<std::string>();
		}
	}
	return units;
}

void populate_location_from_generic(const glz::generic& root, Location& loc) {
	if (!root.is_object()) {
		return;
	}
	const glz::generic::object_t& obj = root.get_object();
	read_double_field(obj, "latitude", loc.latitude);
	read_double_field(obj, "longitude", loc.longitude);
	read_double_field(obj, "elevation", loc.elevation);
	read_double_field(obj, "generationtime_ms", loc.generationtime_ms);

	const glz::generic::object_t::const_iterator utc_it = obj.find("utc_offset_seconds");
	if (utc_it != obj.end() && utc_it->second.is_number()) {
		const double value = utc_it->second.get<double>();
		if (std::isfinite(value) && value >= std::numeric_limits<int>::min() &&
			value <= std::numeric_limits<int>::max()) {
			loc.utc_offset_seconds = static_cast<int>(value);
		}
	}

	const glz::generic::object_t::const_iterator loc_id_it = obj.find("location_id");
	if (loc_id_it != obj.end() && loc_id_it->second.is_number()) {
		loc.location_id = to_safe_int64(loc_id_it->second.get<double>());
	}

	read_string_field(obj, "timezone", loc.timezone);
	read_string_field(obj, "timezone_abbreviation", loc.timezone_abbreviation);
}

void populate_weather_from_generic(const glz::generic& root, WeatherResponse& out) {
	populate_location_from_generic(root, static_cast<Location&>(out));
	out.hourly = extract_timeseries(root, "hourly");
	out.daily = extract_timeseries(root, "daily");
	out.current = extract_timeseries(root, "current");
	out.minutely_15 = extract_timeseries(root, "minutely_15");
	out.hourly_units = extract_units_map(root, "hourly_units");
	out.daily_units = extract_units_map(root, "daily_units");
	out.current_units = extract_units_map(root, "current_units");
	out.minutely_15_units = extract_units_map(root, "minutely_15_units");
}

} // namespace

// ===== Public deserializers =====

Result<void> deserialize_location(std::string_view body, Location& out) {
	return detail::deserialize_object(body, out, populate_location_from_generic);
}

Result<void> deserialize_weather_response(std::string_view body, WeatherResponse& out) {
	return detail::deserialize_object(body, out, populate_weather_from_generic);
}

Result<void> deserialize_weather_responses(std::string_view body,
										   std::vector<WeatherResponse>& out) {
	return detail::deserialize_object_or_array(body, out, populate_weather_from_generic);
}

// ===== Internal helpers exposed to sibling .cpp files =====

namespace detail {

Result<glz::generic> parse_generic_json(std::string_view body) {
	glz::generic root{};
	Result<void> status = read_json_value(body, root);
	if (!status) {
		return std::unexpected(status.error());
	}
	return root;
}

Result<void> check_api_error_fields(const glz::generic& error_val, const glz::generic* reason_val) {
	if (!error_val.is_boolean() || !error_val.get<bool>()) {
		return {};
	}
	std::string reason = "Open-Meteo API error";
	if (reason_val != nullptr && reason_val->is_string() &&
		!reason_val->get<std::string>().empty()) {
		reason = reason_val->get<std::string>();
	}
	return std::unexpected(Error{ErrorCode::InvalidRequest, reason, 0, reason});
}

Result<void> check_api_error(const glz::generic& root) {
	if (!root.is_object()) {
		return {};
	}
	const glz::generic::object_t& obj = root.get_object();
	const glz::generic::object_t::const_iterator err_it = obj.find("error");
	if (err_it == obj.end()) {
		return {};
	}
	const glz::generic::object_t::const_iterator reason_it = obj.find("reason");
	return check_api_error_fields(err_it->second,
								  reason_it != obj.end() ? &reason_it->second : nullptr);
}

Result<void> check_escaped_api_error(std::string_view body) {
	if (body.find("\\u") == std::string_view::npos) {
		return {};
	}
	Result<glz::generic> root = parse_generic_json(body);
	if (!root) {
		return {};
	}
	return check_api_error(*root);
}

void populate_location(const glz::generic& root, Location& loc) {
	populate_location_from_generic(root, loc);
}

void populate_weather(const glz::generic& root, WeatherResponse& out) {
	populate_weather_from_generic(root, out);
}

std::optional<TimeseriesData> grab_timeseries(const glz::generic& root, const char* key) {
	return extract_timeseries(root, key);
}

std::optional<std::unordered_map<std::string, std::string>> grab_units_map(const glz::generic& root,
																		   const char* key) {
	return extract_units_map(root, key);
}

} // namespace detail

} // namespace open_meteo
