// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
//
// Deterministic CTest corpus replay across exact-sized non-NUL-terminated heap
// buffers (ASan redzone). Replays every committed seed in tests/fuzz/corpus/.

#include "open_meteo/error.hpp"
#include "open_meteo/models/common.hpp"
#include "open_meteo/models/elevation.hpp"
#include "open_meteo/models/geocoding.hpp"
#include "open_meteo/models/params.hpp"
#include "open_meteo/models/seasonal.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace open_meteo {
namespace {

struct ExactBuffer {
	std::unique_ptr<char[]> data;
	std::size_t size{0};

	[[nodiscard]] std::string_view view() const noexcept { return {data.get(), size}; }
};

ExactBuffer read_exact_buffer(const std::filesystem::path& path) {
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	EXPECT_TRUE(file.is_open()) << path.string();
	const std::streamoff raw_size = file.tellg();
	if (raw_size <= 0) {
		return {nullptr, 0};
	}
	const std::size_t size = static_cast<std::size_t>(raw_size);
	std::unique_ptr<char[]> buf = std::make_unique<char[]>(size);
	file.seekg(0, std::ios::beg);
	file.read(buf.get(), static_cast<std::streamsize>(size));
	return {std::move(buf), size};
}

std::vector<std::filesystem::path> list_seeds(const std::string& subdir) {
	const std::filesystem::path dir = std::filesystem::path(OPEN_METEO_FUZZ_CORPUS_DIR) / subdir;
	std::vector<std::filesystem::path> files;
	if (!std::filesystem::exists(dir)) {
		return files;
	}
	for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(dir)) {
		if (entry.is_regular_file()) {
			files.push_back(entry.path());
		}
	}
	std::sort(files.begin(), files.end());
	return files;
}

TEST(CorpusReplayTest, ReplaysWeatherResponseSeedsInExactBuffers) {
	const std::vector<std::filesystem::path> seeds = list_seeds("fuzz_weather_response");
	ASSERT_GE(seeds.size(), 6U);

	std::size_t valid_single = 0;
	std::size_t valid_batch = 0;
	for (const std::filesystem::path& path : seeds) {
		const ExactBuffer buf = read_exact_buffer(path);
		const std::string_view input = buf.view();

		Location location{};
		(void)deserialize_location(input, location);

		WeatherResponse weather{};
		weather.latitude = -999.0;
		weather.timezone = "STALE";
		if (deserialize_weather_response(input, weather)) {
			++valid_single;
		}

		std::vector<WeatherResponse> batch;
		if (deserialize_weather_responses(input, batch)) {
			++valid_batch;
		}

		SeasonalResponse seasonal{};
		(void)deserialize_seasonal_response(input, seasonal);

		std::vector<SeasonalResponse> seasonal_batch;
		(void)deserialize_seasonal_responses(input, seasonal_batch);
	}
	EXPECT_GE(valid_single, 5U);
	EXPECT_GE(valid_batch, 6U);
}

TEST(CorpusReplayTest, ReplaysErrorAndModelSeedsInExactBuffers) {
	const std::vector<std::filesystem::path> seeds = list_seeds("fuzz_error_and_models");
	ASSERT_GE(seeds.size(), 4U);

	constexpr std::array<int, 5> kStatuses = {400, 404, 429, 500, 503};
	for (const std::filesystem::path& path : seeds) {
		const ExactBuffer buf = read_exact_buffer(path);
		const std::string_view input = buf.view();

		ElevationResponse elevation{};
		(void)deserialize_elevation_response(input, elevation);

		GeocodingResponse geocoding{};
		(void)deserialize_geocoding_response(input, geocoding);

		const std::string body(input);
		for (int status : kStatuses) {
			const Error err = Error::from_response(status, body);
			EXPECT_EQ(err.http_status, status);
			EXPECT_FALSE(err.message.empty());
		}
	}
}

TEST(CorpusReplayTest, ReplaysQueryEncodingSeedsInExactBuffers) {
	const std::vector<std::filesystem::path> seeds = list_seeds("fuzz_query_encoding");
	ASSERT_GE(seeds.size(), 4U);

	for (const std::filesystem::path& path : seeds) {
		const ExactBuffer buf = read_exact_buffer(path);
		const std::string_view input = buf.view();
		const std::string text(input);

		std::string query;
		append_param(query, "q", text);
		ASSERT_FALSE(query.empty());
		EXPECT_EQ(query.front(), '?');
		EXPECT_EQ(query.find('#'), std::string::npos);
		EXPECT_EQ(query.find(' '), std::string::npos);

		GeocodingParams geo;
		geo.name = text;
		geo.country_code = "US";
		const std::string geo_query = geo.build_query_string();
		EXPECT_EQ(geo_query.front(), '?');
		EXPECT_NE(geo_query.find("&countryCode=US"), std::string::npos);
	}
}

} // namespace
} // namespace open_meteo
