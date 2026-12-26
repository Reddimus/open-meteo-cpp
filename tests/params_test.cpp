// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "open_meteo/models/params.hpp"
#include "open_meteo/types.hpp"

#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace open_meteo {
namespace {

TEST(PreviousRunsParamsTest, PrefersExplicitModelNameOverModels) {
	PreviousRunsParams params;
	params.latitude = 47.61;
	params.longitude = -122.33;
	params.start_date = "2026-04-20";
	params.end_date = "2026-04-20";
	params.hourly = std::vector<std::string>{"temperature_2m"};
	params.models = std::vector<std::string>{"best_match", "gfs_seamless"};
	params.model_name = "hrrr";

	const std::string query = params.build_query_string();

	EXPECT_NE(query.find("model_name=hrrr"), std::string::npos);
	EXPECT_EQ(query.find("models="), std::string::npos);
}

TEST(PreviousRunsParamsTest, KeepsSingletonModelsAsModelsList) {
	PreviousRunsParams params;
	params.latitude = 47.61;
	params.longitude = -122.33;
	params.start_date = "2026-04-20";
	params.end_date = "2026-04-20";
	params.models = std::vector<std::string>{"nbm"};

	const std::string query = params.build_query_string();

	EXPECT_NE(query.find("models=nbm"), std::string::npos);
	EXPECT_EQ(query.find("model_name="), std::string::npos);
}

TEST(PreviousRunsParamsTest, KeepsMultiModelRequestsAsModelsList) {
	PreviousRunsParams params;
	params.latitude = 47.61;
	params.longitude = -122.33;
	params.start_date = "2026-04-20";
	params.end_date = "2026-04-20";
	params.models = std::vector<std::string>{"best_match", "gfs_seamless"};

	const std::string query = params.build_query_string();

	EXPECT_NE(query.find("models=best_match,gfs_seamless"), std::string::npos);
	EXPECT_EQ(query.find("model_name="), std::string::npos);
}

TEST(EnsembleParamsTest, SerializesMultiModelDailyHorizon) {
	EnsembleParams params;
	params.latitude = 40.7128;
	params.longitude = -74.0060;
	params.models =
		std::vector<std::string>{"gfs_seamless", "ecmwf_ifs025", "icon_seamless", "gem_seamless"};
	params.forecast_days = 16;
	params.daily = std::vector<std::string>{"temperature_2m_max", "temperature_2m_min"};

	const std::string query = params.build_query_string();

	EXPECT_NE(query.find("models=gfs_seamless,ecmwf_ifs025,icon_seamless,gem_seamless"),
			  std::string::npos);
	EXPECT_NE(query.find("forecast_days=16"), std::string::npos);
	EXPECT_NE(query.find("daily=temperature_2m_max,temperature_2m_min"), std::string::npos);
}

TEST(ForecastParamsTest, SerializesMultiCoordinateMinutelySolarAndUnixtime) {
	ForecastParams params;
	params.latitudes = {40.7128, 52.52};
	params.longitudes = {-74.006, 13.41};
	params.minutely_15 = std::vector<std::string>{"temperature_2m", "global_tilted_irradiance"};
	params.forecast_minutely_15 = 12;
	params.timeformat = std::string(to_query_value(TimeFormat::Unixtime));
	params.cell_selection = std::string(to_query_value(CellSelection::Nearest));
	params.tilt = 35.0;
	params.azimuth = 0.0;

	EXPECT_TRUE(params.is_multi_location());
	const std::string query = params.build_query_string();
	EXPECT_NE(query.find("latitude=40.7128,52.52"), std::string::npos);
	EXPECT_NE(query.find("longitude=-74.006,13.41"), std::string::npos);
	EXPECT_NE(query.find("minutely_15=temperature_2m,global_tilted_irradiance"), std::string::npos);
	EXPECT_NE(query.find("forecast_minutely_15=12"), std::string::npos);
	EXPECT_NE(query.find("timeformat=unixtime"), std::string::npos);
	EXPECT_NE(query.find("cell_selection=nearest"), std::string::npos);
	EXPECT_NE(query.find("tilt=35"), std::string::npos);
	EXPECT_NE(query.find("azimuth=0"), std::string::npos);
}

TEST(EndpointParamsTest, SerializesMarineAirQualityGeocodingAndSatelliteParams) {
	MarineParams marine;
	marine.latitude = 40.71;
	marine.longitude = -74.0;
	marine.hourly = std::vector<std::string>{"wave_height", "ocean_current_velocity"};
	marine.models = std::vector<std::string>{"ecmwf_wam025", "ncep_gfswave025"};
	marine.length_unit = std::string(to_query_value(LengthUnit::Imperial));
	const std::string marine_q = marine.build_query_string();
	EXPECT_NE(marine_q.find("models=ecmwf_wam025,ncep_gfswave025"), std::string::npos);
	EXPECT_NE(marine_q.find("length_unit=imperial"), std::string::npos);

	AirQualityParams aq;
	aq.latitude = 52.52;
	aq.longitude = 13.41;
	aq.hourly = std::vector<std::string>{"pm2_5", "grass_pollen", "european_aqi"};
	aq.domains = std::string(to_query_value(AirQualityDomain::CamsEurope));
	const std::string aq_q = aq.build_query_string();
	EXPECT_NE(aq_q.find("domains=cams_europe"), std::string::npos);
	EXPECT_NE(aq_q.find("grass_pollen"), std::string::npos);

	GeocodingParams geo;
	geo.name = "Berlin";
	geo.count = 5;
	geo.language = "en";
	geo.country_code = "DE";
	const std::string geo_q = geo.build_query_string();
	EXPECT_NE(geo_q.find("name=Berlin"), std::string::npos);
	EXPECT_NE(geo_q.find("language=en"), std::string::npos);
	EXPECT_NE(geo_q.find("countryCode=DE"), std::string::npos);

	SatelliteRadiationParams sat;
	sat.latitude = 52.52;
	sat.longitude = 13.41;
	sat.start_date = "2025-06-01";
	sat.end_date = "2025-06-02";
	sat.models = std::vector<std::string>{"eumetsat_sarah3"};
	sat.tilt = 30.0;
	sat.azimuth = 10.0;
	const std::string sat_q = sat.build_query_string();
	EXPECT_NE(sat_q.find("models=eumetsat_sarah3"), std::string::npos);
	EXPECT_NE(sat_q.find("tilt=30"), std::string::npos);
	EXPECT_NE(sat_q.find("azimuth=10"), std::string::npos);
}

TEST(EndpointParamsTest, TypedEnumAppendOverloadsSerializeWireValues) {
	std::string query;
	append_param(query, "temperature_unit", TemperatureUnit::Fahrenheit);
	append_param(query, "wind_speed_unit", WindSpeedUnit::Knots);
	append_param(query, "precipitation_unit", PrecipitationUnit::Inch);
	append_param(query, "timeformat", TimeFormat::Unixtime);
	append_param(query, "cell_selection", CellSelection::Sea);
	append_param(query, "length_unit", LengthUnit::Metric);
	append_param(query, "domains", AirQualityDomain::CamsGlobal);
	EXPECT_EQ(query, "?temperature_unit=fahrenheit&wind_speed_unit=kn&precipitation_unit=inch"
					 "&timeformat=unixtime&cell_selection=sea&length_unit=metric"
					 "&domains=cams_global");
}

TEST(ForecastParamsTest, PreservesHighPrecisionCoordinatesWithoutSixDigitTruncation) {
	ForecastParams params;
	params.latitude = 52.520008;
	params.longitude = -122.419416;
	const std::string single = params.build_query_string();
	EXPECT_NE(single.find("latitude=52.520008"), std::string::npos);
	EXPECT_NE(single.find("longitude=-122.419416"), std::string::npos);

	ForecastParams multi;
	multi.latitudes = {52.520008, 35.676192};
	multi.longitudes = {-122.419416, 139.650311};
	const std::string batch = multi.build_query_string();
	EXPECT_NE(batch.find("latitude=52.520008,35.676192"), std::string::npos);
	EXPECT_NE(batch.find("longitude=-122.419416,139.650311"), std::string::npos);
}

TEST(EndpointParamsTest, SeasonalParamsSerializesHourlyAndSixHourlyAlias) {
	SeasonalParams via_hourly;
	via_hourly.latitude = 40.71;
	via_hourly.longitude = -74.0;
	via_hourly.hourly = std::vector<std::string>{"temperature_2m"};
	const std::string hourly_q = via_hourly.build_query_string();
	EXPECT_NE(hourly_q.find("hourly=temperature_2m"), std::string::npos);
	EXPECT_EQ(hourly_q.find("six_hourly="), std::string::npos);

	SeasonalParams via_alias;
	via_alias.latitude = 40.71;
	via_alias.longitude = -74.0;
	via_alias.six_hourly = std::vector<std::string>{"temperature_2m", "precipitation"};
	const std::string alias_q = via_alias.build_query_string();
	EXPECT_NE(alias_q.find("hourly=temperature_2m,precipitation"), std::string::npos);
	EXPECT_EQ(alias_q.find("six_hourly="), std::string::npos);

	SeasonalParams combined;
	combined.latitude = 40.71;
	combined.longitude = -74.0;
	combined.hourly = std::vector<std::string>{"temperature_2m"};
	combined.six_hourly = std::vector<std::string>{"precipitation"};
	const std::string combined_q = combined.build_query_string();
	EXPECT_NE(combined_q.find("hourly=temperature_2m,precipitation"), std::string::npos);
	EXPECT_EQ(combined_q.find("six_hourly="), std::string::npos);

	// Preserve v0.5.0 positional aggregate-initialization layout (`daily` follows `six_hourly`).
	SeasonalParams positional{{},
							  {},
							  {},
							  std::nullopt,
							  std::vector<std::string>{"temperature_2m_max"},
							  std::nullopt,
							  std::nullopt,
							  std::nullopt,
							  std::nullopt,
							  std::nullopt};
	EXPECT_FALSE(positional.six_hourly.has_value());
	EXPECT_FALSE(positional.hourly.has_value());
	ASSERT_TRUE(positional.daily.has_value());
	ASSERT_EQ(positional.daily->size(), 1U);
	EXPECT_EQ(positional.daily->front(), "temperature_2m_max");
}

} // namespace
} // namespace open_meteo
