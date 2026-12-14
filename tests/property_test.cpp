// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
//
// Deterministic SplitMix64 property-based invariant tests (zero external deps):
// - Query parameter percent-encoding & round-trip decoding
// - Null-to-NaN position preservation and reused-output replacement
// - RateLimiter token-bucket conservation and thread safety

#include "open_meteo/models/common.hpp"
#include "open_meteo/models/params.hpp"
#include "open_meteo/rate_limit.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace open_meteo {
namespace {

class SplitMix64 {
public:
	explicit constexpr SplitMix64(std::uint64_t seed) noexcept : state_(seed) {}

	[[nodiscard]] std::uint64_t next() noexcept {
		std::uint64_t z = (state_ += 0x9e3779b97f4a7c15ULL);
		z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
		z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
		return z ^ (z >> 31U);
	}

	[[nodiscard]] std::size_t next_index(std::size_t bound) noexcept {
		return bound == 0 ? 0 : static_cast<std::size_t>(next() % bound);
	}

	[[nodiscard]] bool next_bool() noexcept { return (next() & 1ULL) != 0ULL; }

	[[nodiscard]] double next_temp() noexcept {
		const std::int64_t scaled = static_cast<std::int64_t>(next() % 12000ULL) - 6000;
		return static_cast<double>(scaled) / 100.0;
	}

	[[nodiscard]] std::string next_arbitrary_string(std::size_t max_len) {
		const std::size_t len = next_index(max_len + 1);
		std::string out;
		out.reserve(len);
		constexpr std::string_view kAlphabet = "abcXYZ019-_.~ &?=#%/+:,;[]{}()!@$\t\n\xC3\xA9";
		for (std::size_t i = 0; i < len; ++i) {
			out.push_back(kAlphabet[next_index(kAlphabet.size())]);
		}
		return out;
	}

private:
	std::uint64_t state_;
};

int from_hex(char c) noexcept {
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'A' && c <= 'F') {
		return 10 + (c - 'A');
	}
	if (c >= 'a' && c <= 'f') {
		return 10 + (c - 'a');
	}
	return -1;
}

std::string percent_decode(std::string_view input) {
	std::string out;
	out.reserve(input.size());
	for (std::size_t i = 0; i < input.size(); ++i) {
		if (input[i] == '%') {
			EXPECT_LT(i + 2, input.size());
			if (i + 2 < input.size()) {
				const int hi = from_hex(input[i + 1]);
				const int lo = from_hex(input[i + 2]);
				EXPECT_GE(hi, 0);
				EXPECT_GE(lo, 0);
				out.push_back(static_cast<char>((hi << 4) | lo));
				i += 2;
			}
		} else {
			out.push_back(input[i]);
		}
	}
	return out;
}

std::vector<std::pair<std::string, std::string>> parse_query_pairs(std::string_view query) {
	std::vector<std::pair<std::string, std::string>> pairs;
	if (query.empty()) {
		return pairs;
	}
	EXPECT_EQ(query.front(), '?');
	std::size_t pos = 1;
	while (pos <= query.size()) {
		const std::size_t amp = query.find('&', pos);
		const std::string_view segment =
			amp == std::string_view::npos ? query.substr(pos) : query.substr(pos, amp - pos);
		const std::size_t eq = segment.find('=');
		EXPECT_NE(eq, std::string_view::npos);
		if (eq != std::string_view::npos) {
			pairs.emplace_back(percent_decode(segment.substr(0, eq)),
							   percent_decode(segment.substr(eq + 1)));
		}
		if (amp == std::string_view::npos) {
			break;
		}
		pos = amp + 1;
	}
	return pairs;
}

TEST(PropertyTest, QueryParamRoundTripPreservesArbitraryStrings) {
	SplitMix64 rng(0x51a7beefcafe1234ULL);

	for (int trial = 0; trial < 250; ++trial) {
		const std::size_t count = 1 + rng.next_index(6);
		std::vector<std::pair<std::string, std::string>> expected;
		expected.reserve(count);
		std::string query;

		for (std::size_t i = 0; i < count; ++i) {
			std::string key = "k" + std::to_string(i) + "_" + rng.next_arbitrary_string(8);
			std::string val = rng.next_arbitrary_string(24);
			append_param(query, key, val);
			expected.emplace_back(std::move(key), std::move(val));
		}

		// No unencoded whitespace, '#', or high bytes in encoded query.
		for (char ch : query) {
			const unsigned char c = static_cast<unsigned char>(ch);
			EXPECT_GT(c, 0x20U);
			EXPECT_LT(c, 0x7FU);
			EXPECT_NE(c, '#');
		}

		const std::vector<std::pair<std::string, std::string>> decoded = parse_query_pairs(query);
		ASSERT_EQ(decoded.size(), expected.size());
		for (std::size_t i = 0; i < expected.size(); ++i) {
			EXPECT_EQ(decoded[i].first, expected[i].first);
			EXPECT_EQ(decoded[i].second, expected[i].second);
		}
	}
}

TEST(PropertyTest, MultiCoordinateAndPreviousRunsQueryInvariants) {
	SplitMix64 rng(0x20260500feedfaceULL);

	for (int trial = 0; trial < 120; ++trial) {
		const std::size_t n_coords = 1 + rng.next_index(5);
		ForecastParams params;
		for (std::size_t i = 0; i < n_coords; ++i) {
			params.latitudes.push_back(rng.next_temp());
			params.longitudes.push_back(rng.next_temp());
		}
		params.timeformat = std::string(
			to_query_value(rng.next_bool() ? TimeFormat::Unixtime : TimeFormat::Iso8601));
		const std::string query = params.build_query_string();
		EXPECT_EQ(params.is_multi_location(), n_coords > 1);

		const std::vector<std::pair<std::string, std::string>> pairs = parse_query_pairs(query);
		ASSERT_GE(pairs.size(), 3U);
		EXPECT_EQ(pairs[0].first, "latitude");
		EXPECT_EQ(pairs[1].first, "longitude");
		const std::size_t lat_commas = static_cast<std::size_t>(
			std::count(pairs[0].second.begin(), pairs[0].second.end(), ','));
		const std::size_t lon_commas = static_cast<std::size_t>(
			std::count(pairs[1].second.begin(), pairs[1].second.end(), ','));
		EXPECT_EQ(lat_commas + 1, n_coords);
		EXPECT_EQ(lon_commas + 1, n_coords);

		PreviousRunsParams prev;
		prev.latitude = 40.71;
		prev.longitude = -74.0;
		const std::size_t n_models = 1 + rng.next_index(4);
		std::vector<std::string> models;
		for (std::size_t m = 0; m < n_models; ++m) {
			models.push_back("model_" + std::to_string(m));
		}
		prev.models = models;
		const std::string prev_query = prev.build_query_string();
		if (n_models == 1) {
			EXPECT_NE(prev_query.find("model_name=model_0"), std::string::npos);
			EXPECT_EQ(prev_query.find("models="), std::string::npos);
		} else {
			EXPECT_NE(prev_query.find("models="), std::string::npos);
			EXPECT_EQ(prev_query.find("model_name="), std::string::npos);
		}
	}
}

TEST(PropertyTest, NullToNanPositionPreservationAndReusedOutputReset) {
	SplitMix64 rng(0x00c0ffee42424242ULL);
	WeatherResponse reused;

	for (int trial = 0; trial < 200; ++trial) {
		const std::size_t len = rng.next_index(48);
		const bool use_unixtime = rng.next_bool();
		std::vector<std::optional<double>> expected_num(len);
		std::vector<std::int64_t> expected_ts(len);

		std::string json = R"({"latitude":40.71,"longitude":-74.0,"hourly":{"time":[)";
		for (std::size_t i = 0; i < len; ++i) {
			if (i != 0) {
				json += ',';
			}
			const std::int64_t ts = 1790000000LL + static_cast<std::int64_t>(i * 3600U);
			expected_ts[i] = ts;
			if (use_unixtime) {
				json += std::to_string(ts);
			} else {
				char buf[64];
				std::snprintf(buf, sizeof(buf), "\"2026-05-%02zuT%02zu:00\"", 1 + (i / 24), i % 24);
				json += buf;
			}
		}
		json += R"(],"series_a":[)";
		for (std::size_t i = 0; i < len; ++i) {
			if (i != 0) {
				json += ',';
			}
			if (rng.next_index(3) == 0) {
				expected_num[i] = std::nullopt;
				json += "null";
			} else {
				const double val = rng.next_temp();
				expected_num[i] = val;
				char buf[64];
				std::snprintf(buf, sizeof(buf), "%.2f", val);
				json += buf;
			}
		}
		json += "]}}";

		// Pollute reused struct before every iteration.
		reused.latitude = -123.0;
		reused.timezone = "STALE_TZ";
		reused.daily = TimeseriesData{};

		// Copy into an exact-sized non-NUL-terminated buffer to guard ASan bounds.
		std::unique_ptr<char[]> exact = std::make_unique<char[]>(json.size());
		std::copy_n(json.data(), json.size(), exact.get());

		const Result<void> res =
			deserialize_weather_response(std::string_view(exact.get(), json.size()), reused);
		ASSERT_TRUE(res.has_value()) << (res ? "" : res.error().message);
		EXPECT_TRUE(reused.timezone.empty());
		EXPECT_FALSE(reused.daily.has_value());
		ASSERT_TRUE(reused.hourly.has_value());
		ASSERT_EQ(reused.hourly->time.size(), len);

		if (use_unixtime) {
			ASSERT_EQ(reused.hourly->unix_time.size(), len);
			for (std::size_t i = 0; i < len; ++i) {
				EXPECT_EQ(reused.hourly->unix_time[i], expected_ts[i]);
				EXPECT_EQ(reused.hourly->time[i], std::to_string(expected_ts[i]));
			}
		} else {
			EXPECT_TRUE(reused.hourly->unix_time.empty());
		}

		const auto it = reused.hourly->values.find("series_a");
		ASSERT_NE(it, reused.hourly->values.end());
		ASSERT_EQ(it->second.size(), len);
		for (std::size_t i = 0; i < len; ++i) {
			if (!expected_num[i].has_value()) {
				EXPECT_TRUE(std::isnan(it->second[i])) << "trial=" << trial << " idx=" << i;
			} else {
				EXPECT_NEAR(it->second[i], *expected_num[i], 1e-9)
					<< "trial=" << trial << " idx=" << i;
			}
		}
	}
}

TEST(PropertyTest, MultiLocationBatchArrayPreservesCountAndLocationIds) {
	SplitMix64 rng(0xdeadbeef01020304ULL);

	for (int trial = 0; trial < 80; ++trial) {
		const std::size_t locations = 1 + rng.next_index(8);
		std::string json = "[";
		for (std::size_t i = 0; i < locations; ++i) {
			if (i != 0) {
				json += ',';
			}
			json += R"({"latitude":)" + std::to_string(10.0 + static_cast<double>(i)) +
					R"(,"longitude":)" + std::to_string(-20.0 - static_cast<double>(i)) +
					R"(,"location_id":)" + std::to_string(i) +
					R"(,"current":{"time":1797239700,"temperature_2m":)" +
					(rng.next_bool() ? "null" : "15.5") + "}}";
		}
		json += "]";

		std::vector<WeatherResponse> batch;
		const Result<void> res = deserialize_weather_responses(json, batch);
		ASSERT_TRUE(res.has_value()) << (res ? "" : res.error().message);
		ASSERT_EQ(batch.size(), locations);
		for (std::size_t i = 0; i < locations; ++i) {
			ASSERT_TRUE(batch[i].location_id.has_value());
			EXPECT_EQ(*batch[i].location_id, static_cast<std::int64_t>(i));
			ASSERT_TRUE(batch[i].current.has_value());
			ASSERT_EQ(batch[i].current->unix_time.size(), 1U);
			EXPECT_EQ(batch[i].current->unix_time.front(), 1797239700LL);
		}
	}
}

TEST(PropertyTest, RateLimiterInvariantsAndConcurrentConservation) {
	SplitMix64 rng(0x13579bdf2468ace0ULL);

	// 1) Normalization + burst + zero-wait invariants across random configs.
	for (int trial = 0; trial < 100; ++trial) {
		const std::uint16_t raw_max = static_cast<std::uint16_t>(rng.next_index(64));
		const std::uint16_t raw_init = static_cast<std::uint16_t>(rng.next_index(80));
		const std::int64_t raw_interval = static_cast<std::int64_t>(rng.next_index(200)) - 20;

		RateLimiter limiter({.max_tokens = raw_max,
							 .refill_interval = std::chrono::milliseconds{raw_interval},
							 .initial_tokens = raw_init});

		EXPECT_GE(limiter.config().max_tokens, 1U);
		EXPECT_GT(limiter.config().refill_interval.count(), 0);
		EXPECT_LE(limiter.config().initial_tokens, limiter.config().max_tokens);
		EXPECT_LE(limiter.available_tokens(), limiter.config().max_tokens);
	}

	// 2) Exact burst conservation & reset with long refill interval.
	for (int trial = 0; trial < 30; ++trial) {
		const std::uint16_t cap = static_cast<std::uint16_t>(1 + rng.next_index(32));
		const std::uint16_t init = static_cast<std::uint16_t>(rng.next_index(cap + 1));
		RateLimiter limiter(
			{.max_tokens = cap, .refill_interval = std::chrono::hours{1}, .initial_tokens = init});

		std::uint16_t granted = 0;
		for (std::uint16_t i = 0; i < init + 5; ++i) {
			if (limiter.try_acquire()) {
				++granted;
			}
		}
		EXPECT_EQ(granted, init);
		EXPECT_FALSE(limiter.acquire_for(std::chrono::milliseconds::zero()));

		limiter.reset();
		EXPECT_EQ(limiter.available_tokens(), init);
	}

	// 3) Multi-threaded conservation under contention (TSan verified).
	constexpr std::uint16_t kBudget = 40;
	RateLimiter shared({.max_tokens = kBudget,
						.refill_interval = std::chrono::hours{1},
						.initial_tokens = kBudget});
	std::atomic<int> total_acquired{0};
	std::vector<std::thread> workers;
	for (int t = 0; t < 4; ++t) {
		workers.emplace_back([&]() {
			for (int k = 0; k < 30; ++k) {
				if (shared.try_acquire()) {
					total_acquired.fetch_add(1, std::memory_order_relaxed);
				}
				(void)shared.available_tokens();
			}
		});
	}
	for (std::thread& worker : workers) {
		worker.join();
	}
	EXPECT_EQ(total_acquired.load(std::memory_order_relaxed), kBudget);
}

} // namespace
} // namespace open_meteo
