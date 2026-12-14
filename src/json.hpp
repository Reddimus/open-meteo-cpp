// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

#include "open_meteo/error.hpp"

#include <glaze/glaze.hpp>
#include <string_view>
#include <utility>

namespace open_meteo::detail {

struct JsonReadOptions : glz::opts {
	bool validate_trailing_whitespace = true;
	bool validate_skipped = true;
};

inline constexpr JsonReadOptions kJsonReadOptions{
	{.null_terminated = false, .error_on_unknown_keys = false}};

/// Bounded complete JSON parse using Glaze with strong replacement semantics.
template <typename T>
[[nodiscard]] Result<void> read_json_value(std::string_view body, T& out) {
	T parsed{};
	const glz::error_ctx ec = glz::read<kJsonReadOptions>(parsed, body);
	if (ec) {
		return std::unexpected(Error::parse(glz::format_error(ec, body)));
	}
	out = std::move(parsed);
	return {};
}

} // namespace open_meteo::detail
