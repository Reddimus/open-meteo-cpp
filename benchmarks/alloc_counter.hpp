// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

namespace open_meteo::bench {

struct AllocStats {
	std::uint64_t allocations{0};
	std::uint64_t bytes{0};
};

/// Enable or disable thread-local allocation counting.
void set_alloc_tracking(bool enabled) noexcept;

/// Reset thread-local allocation counters to zero.
void reset_alloc_stats() noexcept;

/// Read current thread-local allocation counters.
[[nodiscard]] AllocStats read_alloc_stats() noexcept;

} // namespace open_meteo::bench
