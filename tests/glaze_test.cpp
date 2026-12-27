// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
//
// Glaze-deserializer tests — verify parse output shape across weather,
// multi-coordinate batch arrays, unixtime timestamps, minutely_15, elevation,
// geocoding, and seasonal responses.

#include "open_meteo/models/common.hpp"
#include "open_meteo/models/elevation.hpp"
#include "open_meteo/models/forecast.hpp"
#include "open_meteo/models/geocoding.hpp"
#include "open_meteo/models/seasonal.hpp"

#include <cmath>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace open_meteo {
namespace {

TEST(GlazeDeserializerTest, ParsesForecastWithMixedNumericAndStringSeries) {
	const std::string body = R"({
		"latitude": 40.7128,
		"longitude": -74.006,
		"elevation": 17.0,
		"generationtime_ms": 0.45,
		"utc_offset_seconds": -14400,
		"timezone": "America/New_York",
		"timezone_abbreviation": "EDT",
		"hourly_units": {"temperature_2m": "°C", "weather_code": "wmo"},
		"hourly": {
			"time": ["2026-05-11T00:00", "2026-05-11T01:00", "2026-05-11T02:00"],
			"temperature_2m": [12.3, null, 13.1],
			"weather_code": ["clear", "partly_cloudy", "overcast"]
		}
	})";

	ForecastResponse resp;
	Result<void> r = deserialize_weather_response(body, resp);
	ASSERT_TRUE(r.has_value()) << (r ? "" : r.error().message);

	EXPECT_DOUBLE_EQ(resp.latitude, 40.7128);
	EXPECT_DOUBLE_EQ(resp.longitude, -74.006);
	EXPECT_DOUBLE_EQ(resp.elevation, 17.0);
	EXPECT_EQ(resp.utc_offset_seconds, -14400);
	EXPECT_EQ(resp.timezone, "America/New_York");
	EXPECT_EQ(resp.timezone_abbreviation, "EDT");

	ASSERT_TRUE(resp.hourly.has_value());
	ASSERT_EQ(resp.hourly->time.size(), 3U);
	EXPECT_EQ(resp.hourly->time[0], "2026-05-11T00:00");

	std::unordered_map<std::string, std::vector<double>>::const_iterator t_it =
		resp.hourly->values.find("temperature_2m");
	ASSERT_NE(t_it, resp.hourly->values.end());
	ASSERT_EQ(t_it->second.size(), 3U);
	EXPECT_DOUBLE_EQ(t_it->second[0], 12.3);
	EXPECT_TRUE(std::isnan(t_it->second[1]));
	EXPECT_DOUBLE_EQ(t_it->second[2], 13.1);

	EXPECT_EQ(resp.hourly->values.find("weather_code"), resp.hourly->values.end());
	std::unordered_map<std::string, std::vector<std::string>>::const_iterator w_it =
		resp.hourly->string_values.find("weather_code");
	ASSERT_NE(w_it, resp.hourly->string_values.end());
	ASSERT_EQ(w_it->second.size(), 3U);
	EXPECT_EQ(w_it->second[1], "partly_cloudy");

	ASSERT_TRUE(resp.hourly_units.has_value());
	EXPECT_EQ((*resp.hourly_units)["temperature_2m"], "°C");

	EXPECT_FALSE(resp.daily.has_value());
	EXPECT_FALSE(resp.current.has_value());
}

TEST(GlazeDeserializerTest, ParsesMultiCoordinateBatchUnixtimeAndMinutely15) {
	const std::string body = R"([
		{
			"latitude": 40.71,
			"longitude": -73.99,
			"elevation": 32.0,
			"utc_offset_seconds": 0,
			"timezone": "GMT",
			"current_units": {"time": "unixtime", "temperature_2m": "°C"},
			"current": {"time": 1797239700, "temperature_2m": 8.0},
			"minutely_15_units": {"temperature_2m": "°C"},
			"minutely_15": {
				"time": [1797239700, 1797240600],
				"temperature_2m": [8.0, null]
			}
		},
		{
			"latitude": 52.51,
			"longitude": 13.41,
			"elevation": 38.0,
			"location_id": 1,
			"utc_offset_seconds": 0,
			"timezone": "GMT",
			"hourly": {
				"time": [1797206400, 1797210000],
				"temperature_2m": [4.2, 4.5]
			}
		}
	])";

	std::vector<WeatherResponse> batch;
	Result<void> r = deserialize_weather_responses(body, batch);
	ASSERT_TRUE(r.has_value()) << (r ? "" : r.error().message);
	ASSERT_EQ(batch.size(), 2U);

	ASSERT_TRUE(batch[0].current.has_value());
	ASSERT_EQ(batch[0].current->unix_time.size(), 1U);
	EXPECT_EQ(batch[0].current->unix_time[0], 1797239700LL);
	EXPECT_EQ(batch[0].current->time[0], "1797239700");
	EXPECT_DOUBLE_EQ(batch[0].current->values.at("temperature_2m").front(), 8.0);

	ASSERT_TRUE(batch[0].minutely_15.has_value());
	ASSERT_EQ(batch[0].minutely_15->unix_time.size(), 2U);
	EXPECT_EQ(batch[0].minutely_15->unix_time[1], 1797240600LL);
	EXPECT_TRUE(std::isnan(batch[0].minutely_15->values.at("temperature_2m")[1]));
	ASSERT_TRUE(batch[0].minutely_15_units.has_value());
	EXPECT_EQ((*batch[0].minutely_15_units)["temperature_2m"], "°C");

	ASSERT_TRUE(batch[1].location_id.has_value());
	EXPECT_EQ(*batch[1].location_id, 1LL);
	ASSERT_TRUE(batch[1].hourly.has_value());
	ASSERT_EQ(batch[1].hourly->unix_time.size(), 2U);
	EXPECT_DOUBLE_EQ(batch[1].hourly->values.at("temperature_2m")[1], 4.5);
}

TEST(GlazeDeserializerTest, NormalizesSingleObjectInBatchDeserializerAndRejectsNonObjects) {
	std::vector<WeatherResponse> batch;
	Result<void> single =
		deserialize_weather_responses(R"({"latitude":12.5,"longitude":34.5})", batch);
	ASSERT_TRUE(single.has_value());
	ASSERT_EQ(batch.size(), 1U);
	EXPECT_DOUBLE_EQ(batch[0].latitude, 12.5);

	Result<void> bad_elem = deserialize_weather_responses(R"([{"latitude":1.0}, 42])", batch);
	EXPECT_FALSE(bad_elem.has_value());
	// Strong guarantee: previous valid `batch` untouched on failure.
	ASSERT_EQ(batch.size(), 1U);
	EXPECT_DOUBLE_EQ(batch.front().latitude, 12.5);
}

TEST(GlazeDeserializerTest, ParsesElevationArray) {
	const std::string body = R"({"elevation": [17.0, 23.5, 100.25]})";
	ElevationResponse resp;
	Result<void> r = deserialize_elevation_response(body, resp);
	ASSERT_TRUE(r.has_value()) << (r ? "" : r.error().message);
	ASSERT_EQ(resp.elevation.size(), 3U);
	EXPECT_DOUBLE_EQ(resp.elevation[0], 17.0);
	EXPECT_DOUBLE_EQ(resp.elevation[2], 100.25);
}

TEST(GlazeDeserializerTest, ParsesGeocodingWithOptionalFields) {
	const std::string body = R"({
		"results": [
			{
				"id": 5128581,
				"name": "New York",
				"latitude": 40.7128,
				"longitude": -74.006,
				"elevation": 10.0,
				"feature_code": "PPL",
				"timezone": "America/New_York",
				"country": "United States",
				"country_code": "US",
				"admin1": "New York",
				"admin4": "Manhattan",
				"population": 8175133,
				"postcodes": ["10001", "10002"]
			},
			{
				"id": 5128582,
				"name": "Newark",
				"latitude": 40.7357,
				"longitude": -74.1724,
				"elevation": 5.0,
				"timezone": "America/New_York",
				"country": "United States",
				"country_code": "US"
			}
		],
		"generationtime_ms": 0.31
	})";

	GeocodingResponse resp;
	Result<void> r = deserialize_geocoding_response(body, resp);
	ASSERT_TRUE(r.has_value()) << (r ? "" : r.error().message);
	ASSERT_EQ(resp.results.size(), 2U);

	const GeocodingResult& ny = resp.results[0];
	EXPECT_EQ(ny.id, 5128581);
	EXPECT_EQ(ny.name, "New York");
	ASSERT_TRUE(ny.feature_code.has_value());
	EXPECT_EQ(*ny.feature_code, "PPL");
	ASSERT_TRUE(ny.admin1.has_value());
	EXPECT_EQ(*ny.admin1, "New York");
	ASSERT_TRUE(ny.admin4.has_value());
	EXPECT_EQ(*ny.admin4, "Manhattan");
	ASSERT_TRUE(ny.population.has_value());
	EXPECT_EQ(*ny.population, 8175133);
	ASSERT_TRUE(ny.postcodes.has_value());
	ASSERT_EQ(ny.postcodes->size(), 2U);
	EXPECT_EQ((*ny.postcodes)[0], "10001");

	const GeocodingResult& nk = resp.results[1];
	EXPECT_EQ(nk.id, 5128582);
	EXPECT_FALSE(nk.feature_code.has_value());
	EXPECT_FALSE(nk.admin1.has_value());
	EXPECT_FALSE(nk.admin4.has_value());
	EXPECT_FALSE(nk.population.has_value());
	EXPECT_FALSE(nk.postcodes.has_value());
}

TEST(GlazeDeserializerTest, ParsesSeasonalExtrasAndBatch) {
	const std::string body = R"({
		"latitude": 40.0,
		"longitude": -74.0,
		"elevation": 5.0,
		"generationtime_ms": 1.0,
		"utc_offset_seconds": 0,
		"timezone": "GMT",
		"timezone_abbreviation": "GMT",
		"six_hourly": {"time": ["2026-05-11T00:00"], "temperature_2m": [10.0]},
		"weekly":     {"time": ["2026-W19"],         "temperature_2m_mean": [11.5]},
		"monthly":    {"time": ["2026-05"],          "temperature_2m_mean": [12.0]},
		"weekly_units":  {"temperature_2m_mean": "°C"}
	})";

	SeasonalResponse resp;
	Result<void> r = deserialize_seasonal_response(body, resp);
	ASSERT_TRUE(r.has_value()) << (r ? "" : r.error().message);

	ASSERT_TRUE(resp.six_hourly.has_value());
	ASSERT_EQ(resp.six_hourly->time.size(), 1U);
	ASSERT_TRUE(resp.weekly.has_value());
	EXPECT_EQ(resp.weekly->time[0], "2026-W19");
	ASSERT_TRUE(resp.monthly.has_value());

	ASSERT_TRUE(resp.weekly_units.has_value());
	EXPECT_EQ((*resp.weekly_units)["temperature_2m_mean"], "°C");

	EXPECT_FALSE(resp.hourly.has_value());
	EXPECT_FALSE(resp.daily.has_value());

	std::vector<SeasonalResponse> seasonal_batch;
	Result<void> batch_r =
		deserialize_seasonal_responses("[" + body + "," + body + "]", seasonal_batch);
	ASSERT_TRUE(batch_r.has_value());
	EXPECT_EQ(seasonal_batch.size(), 2U);
}

TEST(GlazeDeserializerTest, RejectsOutOfRangeIntegerTimestampsAndIdsSafely) {
	const std::string body = R"({
		"latitude": 40.71,
		"longitude": -74.0,
		"utc_offset_seconds": 1e30,
		"location_id": 9223372036854775808,
		"hourly": {
			"time": [9223372036854775808, -1e30, 1797206400],
			"temperature_2m": [12.5, null, 13.0]
		},
		"current": {
			"time": 9223372036854775808,
			"temperature_2m": 11.0
		}
	})";

	WeatherResponse resp;
	Result<void> r = deserialize_weather_response(body, resp);
	ASSERT_TRUE(r.has_value()) << (r ? "" : r.error().message);
	EXPECT_FALSE(resp.location_id.has_value());
	EXPECT_EQ(resp.utc_offset_seconds, 0);
	ASSERT_TRUE(resp.hourly.has_value());
	ASSERT_EQ(resp.hourly->unix_time.size(), 3U);
	EXPECT_EQ(resp.hourly->unix_time[0], 0);
	EXPECT_EQ(resp.hourly->unix_time[1], 0);
	EXPECT_EQ(resp.hourly->unix_time[2], 1797206400LL);
	ASSERT_TRUE(resp.current.has_value());
	EXPECT_TRUE(resp.current->unix_time.empty());
	EXPECT_EQ(resp.current->time.size(), 1U);
}

TEST(GlazeDeserializerTest, RejectsInvalidJson) {
	const std::string body = R"({"latitude": "this is not a number)";
	ForecastResponse resp;
	Result<void> r = deserialize_weather_response(body, resp);
	EXPECT_FALSE(r.has_value());
}

TEST(GlazeDeserializerTest, RejectsApiErrorEnvelopesWithoutMutatingOutputs) {
	const std::string body = R"({"error": true, "reason": "Daily API request limit exceeded"})";

	WeatherResponse weather;
	weather.latitude = 40.71;
	const Result<void> w = deserialize_weather_response(body, weather);
	ASSERT_FALSE(w.has_value());
	EXPECT_EQ(w.error().code, ErrorCode::InvalidRequest);
	EXPECT_EQ(w.error().detail, "Daily API request limit exceeded");
	EXPECT_DOUBLE_EQ(weather.latitude, 40.71);

	std::vector<WeatherResponse> batch(1);
	batch[0].latitude = 52.52;
	const Result<void> wb = deserialize_weather_responses(body, batch);
	ASSERT_FALSE(wb.has_value());
	EXPECT_EQ(wb.error().code, ErrorCode::InvalidRequest);
	ASSERT_EQ(batch.size(), 1U);
	EXPECT_DOUBLE_EQ(batch.front().latitude, 52.52);

	SeasonalResponse seasonal;
	seasonal.latitude = 12.0;
	const Result<void> s = deserialize_seasonal_response(body, seasonal);
	ASSERT_FALSE(s.has_value());
	EXPECT_EQ(s.error().code, ErrorCode::InvalidRequest);
	EXPECT_DOUBLE_EQ(seasonal.latitude, 12.0);

	ElevationResponse elev;
	elev.elevation = {32.0};
	const Result<void> e = deserialize_elevation_response(body, elev);
	ASSERT_FALSE(e.has_value());
	EXPECT_EQ(e.error().code, ErrorCode::InvalidRequest);
	EXPECT_EQ(e.error().detail, "Daily API request limit exceeded");
	ASSERT_EQ(elev.elevation.size(), 1U);

	GeocodingResponse geo;
	geo.generationtime_ms = 1.5;
	const Result<void> g = deserialize_geocoding_response(body, geo);
	ASSERT_FALSE(g.has_value());
	EXPECT_EQ(g.error().code, ErrorCode::InvalidRequest);
	EXPECT_DOUBLE_EQ(geo.generationtime_ms, 1.5);

	// Empty geocoding search result without error key still succeeds.
	GeocodingResponse empty_geo;
	const Result<void> ok_empty =
		deserialize_geocoding_response(R"({"generationtime_ms": 0.17})", empty_geo);
	ASSERT_TRUE(ok_empty.has_value());
	EXPECT_TRUE(empty_geo.results.empty());

	// Hybrid payload containing both `"error": true` and non-empty data must still be rejected.
	ElevationResponse hybrid_elev;
	hybrid_elev.elevation = {99.0};
	const Result<void> he = deserialize_elevation_response(
		R"({"error":true,"reason":"failed","elevation":[32.0]})", hybrid_elev);
	ASSERT_FALSE(he.has_value());
	EXPECT_EQ(he.error().code, ErrorCode::InvalidRequest);
	EXPECT_EQ(he.error().detail, "failed");
	ASSERT_EQ(hybrid_elev.elevation.size(), 1U);
	EXPECT_DOUBLE_EQ(hybrid_elev.elevation.front(), 99.0);

	GeocodingResponse hybrid_geo;
	hybrid_geo.generationtime_ms = 2.5;
	const Result<void> hg = deserialize_geocoding_response(
		R"({"error":true,"reason":"quota","results":[
			{"id":1,"name":"X","latitude":0,"longitude":0}]})",
		hybrid_geo);
	ASSERT_FALSE(hg.has_value());
	EXPECT_EQ(hg.error().code, ErrorCode::InvalidRequest);
	EXPECT_EQ(hg.error().detail, "quota");
	EXPECT_DOUBLE_EQ(hybrid_geo.generationtime_ms, 2.5);

	// Unicode-escaped `"error"` key must also be rejected across generic and reflected decoders.
	const std::string escaped = R"({"err\u006fr":true,"reason":"bad","elevation":[32.0]})";
	WeatherResponse esc_weather;
	esc_weather.latitude = 10.0;
	const Result<void> ew = deserialize_weather_response(escaped, esc_weather);
	ASSERT_FALSE(ew.has_value());
	EXPECT_EQ(ew.error().code, ErrorCode::InvalidRequest);
	EXPECT_EQ(ew.error().detail, "bad");
	EXPECT_DOUBLE_EQ(esc_weather.latitude, 10.0);

	ElevationResponse esc_elev;
	esc_elev.elevation = {42.0};
	const Result<void> ee = deserialize_elevation_response(escaped, esc_elev);
	ASSERT_FALSE(ee.has_value());
	EXPECT_EQ(ee.error().code, ErrorCode::InvalidRequest);
	EXPECT_EQ(ee.error().detail, "bad");
	ASSERT_EQ(esc_elev.elevation.size(), 1U);
	EXPECT_DOUBLE_EQ(esc_elev.elevation.front(), 42.0);

	GeocodingResponse esc_geo;
	esc_geo.generationtime_ms = 3.5;
	const Result<void> eg = deserialize_geocoding_response(escaped, esc_geo);
	ASSERT_FALSE(eg.has_value());
	EXPECT_EQ(eg.error().code, ErrorCode::InvalidRequest);
	EXPECT_EQ(eg.error().detail, "bad");
	EXPECT_DOUBLE_EQ(esc_geo.generationtime_ms, 3.5);
}

} // namespace
} // namespace open_meteo
