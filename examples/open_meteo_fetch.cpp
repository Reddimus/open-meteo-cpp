// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
//
// open-meteo-fetch — lean opt-in CLI (-DOPEN_METEO_BUILD_CLI=ON) showcasing
// forecast, multi-coordinate batch, air-quality, and geocoding queries.

#include "open_meteo/open_meteo.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

void print_usage() {
	std::cout
		<< "open-meteo-fetch (open-meteo-cpp 0.5.0)\n"
		<< "Usage:\n"
		<< "  open-meteo-fetch forecast [lat lon] [--fahrenheit] [--unixtime]\n"
		<< "  open-meteo-fetch batch <lat1,lat2> <lon1,lon2>\n"
		<< "  open-meteo-fetch air-quality [lat lon] [--domain auto|cams_europe|cams_global]\n"
		<< "  open-meteo-fetch geocode <query> [--country XX] [--count N]\n";
}

std::optional<double> parse_finite_double(std::string_view text) {
	if (text.empty() || std::isspace(static_cast<unsigned char>(text.front())) != 0) {
		return std::nullopt;
	}
	const std::string buf(text);
	char* end = nullptr;
	errno = 0;
	const double val = std::strtod(buf.c_str(), &end);
	if (errno == ERANGE || end != buf.c_str() + buf.size() || !std::isfinite(val)) {
		return std::nullopt;
	}
	return val;
}

std::optional<int> parse_positive_int(std::string_view text) {
	if (text.empty()) {
		return std::nullopt;
	}
	int val = 0;
	const std::from_chars_result res = std::from_chars(text.data(), text.data() + text.size(), val);
	if (res.ec != std::errc{} || res.ptr != text.data() + text.size() || val <= 0) {
		return std::nullopt;
	}
	return val;
}

std::optional<std::vector<double>> parse_csv_doubles(std::string_view input) {
	std::vector<double> out;
	std::size_t pos = 0;
	while (pos <= input.size()) {
		const std::size_t comma = input.find(',', pos);
		const std::string_view token =
			comma == std::string_view::npos ? input.substr(pos) : input.substr(pos, comma - pos);
		if (token.empty()) {
			return std::nullopt;
		}
		const std::optional<double> val = parse_finite_double(token);
		if (!val) {
			return std::nullopt;
		}
		out.push_back(*val);
		if (comma == std::string_view::npos) {
			break;
		}
		pos = comma + 1;
	}
	return out;
}

void print_forecast_table(const open_meteo::ForecastResponse& resp, std::string_view unit_label) {
	std::cout << std::fixed << std::setprecision(2);
	std::cout << "Location  : (" << resp.latitude << ", " << resp.longitude << ")"
			  << "  elev=" << resp.elevation << "m  tz=" << resp.timezone << "\n";
	if (resp.current && !resp.current->time.empty()) {
		const auto temp_it = resp.current->values.find("temperature_2m");
		const auto wind_it = resp.current->values.find("wind_speed_10m");
		std::cout << "Current   : " << resp.current->time.front();
		if (temp_it != resp.current->values.end() && !temp_it->second.empty()) {
			std::cout << "  temp=" << temp_it->second.front() << unit_label;
		}
		if (wind_it != resp.current->values.end() && !wind_it->second.empty()) {
			std::cout << "  wind=" << wind_it->second.front() << " km/h";
		}
		std::cout << "\n";
	}
	if (!resp.hourly || resp.hourly->time.empty()) {
		return;
	}
	const auto temp_it = resp.hourly->values.find("temperature_2m");
	const auto precip_it = resp.hourly->values.find("precipitation");
	const std::size_t rows = std::min<std::size_t>(6, resp.hourly->time.size());
	std::cout << "\n  Timestamp           Temp (" << unit_label << ")   Precip (mm)\n"
			  << "  ------------------  ----------  -----------\n";
	for (std::size_t i = 0; i < rows; ++i) {
		std::cout << "  " << std::left << std::setw(18) << resp.hourly->time[i] << "  "
				  << std::right << std::setw(10);
		if (temp_it != resp.hourly->values.end() && i < temp_it->second.size() &&
			!std::isnan(temp_it->second[i])) {
			std::cout << temp_it->second[i];
		} else {
			std::cout << "NaN";
		}
		std::cout << "  " << std::setw(11);
		if (precip_it != resp.hourly->values.end() && i < precip_it->second.size() &&
			!std::isnan(precip_it->second[i])) {
			std::cout << precip_it->second[i];
		} else {
			std::cout << "NaN";
		}
		std::cout << "\n";
	}
}

int run_forecast(int argc, char** argv) {
	open_meteo::ForecastParams params;
	params.latitude = 40.7128;
	params.longitude = -74.0060;
	params.hourly = std::vector<std::string>{"temperature_2m", "precipitation"};
	params.current = std::vector<std::string>{"temperature_2m", "wind_speed_10m"};
	params.forecast_days = 1;
	params.timezone = "auto";
	std::string unit_label = "°C";

	int positional = 0;
	for (int i = 2; i < argc; ++i) {
		const std::string_view arg(argv[i]);
		if (arg == "--fahrenheit") {
			params.temperature_unit =
				std::string(open_meteo::to_query_value(open_meteo::TemperatureUnit::Fahrenheit));
			unit_label = "°F";
		} else if (arg == "--unixtime") {
			params.timeformat =
				std::string(open_meteo::to_query_value(open_meteo::TimeFormat::Unixtime));
		} else if (arg.starts_with("--")) {
			std::cerr << "Unknown option for forecast: " << arg << "\n";
			return EXIT_FAILURE;
		} else if (positional == 0) {
			const std::optional<double> lat = parse_finite_double(arg);
			if (!lat) {
				std::cerr << "Invalid latitude: " << arg << "\n";
				return EXIT_FAILURE;
			}
			params.latitude = *lat;
			++positional;
		} else if (positional == 1) {
			const std::optional<double> lon = parse_finite_double(arg);
			if (!lon) {
				std::cerr << "Invalid longitude: " << arg << "\n";
				return EXIT_FAILURE;
			}
			params.longitude = *lon;
			++positional;
		} else {
			std::cerr << "Unexpected extra argument for forecast: " << arg << "\n";
			return EXIT_FAILURE;
		}
	}
	if (positional == 1) {
		std::cerr << "forecast requires both <lat> and <lon> when specifying coordinates\n";
		return EXIT_FAILURE;
	}

	open_meteo::OpenMeteoClient client{open_meteo::OpenMeteoClient::Config{}};
	open_meteo::Result<open_meteo::ForecastResponse> res = client.get_forecast(params);
	if (!res) {
		std::cerr << "Error (" << open_meteo::to_string(res.error().code)
				  << "): " << res.error().message << "\n";
		return EXIT_FAILURE;
	}
	print_forecast_table(*res, unit_label);
	return EXIT_SUCCESS;
}

int run_batch(int argc, char** argv) {
	if (argc != 4) {
		std::cerr << "batch requires exactly <lat1,lat2,...> <lon1,lon2,...>\n";
		return EXIT_FAILURE;
	}
	const std::optional<std::vector<double>> lats = parse_csv_doubles(argv[2]);
	const std::optional<std::vector<double>> lons = parse_csv_doubles(argv[3]);
	if (!lats || !lons || lats->size() != lons->size()) {
		std::cerr << "batch requires equal-length comma-separated numeric coordinates\n";
		return EXIT_FAILURE;
	}
	open_meteo::ForecastParams params;
	params.latitudes = *lats;
	params.longitudes = *lons;
	params.current = std::vector<std::string>{"temperature_2m", "wind_speed_10m"};
	params.forecast_days = 1;

	open_meteo::OpenMeteoClient client{open_meteo::OpenMeteoClient::Config{}};
	open_meteo::Result<std::vector<open_meteo::ForecastResponse>> res =
		client.get_forecast_batch(params);
	if (!res) {
		std::cerr << "Error (" << open_meteo::to_string(res.error().code)
				  << "): " << res.error().message << "\n";
		return EXIT_FAILURE;
	}

	std::cout << std::fixed << std::setprecision(2);
	std::cout << "Batch results (" << res->size() << " locations):\n";
	for (std::size_t i = 0; i < res->size(); ++i) {
		const open_meteo::ForecastResponse& loc = (*res)[i];
		std::cout << "  [" << i << "] (" << loc.latitude << ", " << loc.longitude << ")";
		if (loc.current) {
			const auto temp_it = loc.current->values.find("temperature_2m");
			if (temp_it != loc.current->values.end() && !temp_it->second.empty()) {
				std::cout << "  temp=" << temp_it->second.front() << "°C";
			}
		}
		std::cout << "  elev=" << loc.elevation << "m\n";
	}
	return EXIT_SUCCESS;
}

int run_air_quality(int argc, char** argv) {
	open_meteo::AirQualityParams params;
	params.latitude = 40.7128;
	params.longitude = -74.0060;
	params.hourly = std::vector<std::string>{"pm2_5", "pm10", "us_aqi"};
	params.forecast_days = 1;

	int positional = 0;
	for (int i = 2; i < argc; ++i) {
		const std::string_view arg(argv[i]);
		if (arg == "--domain") {
			if (i + 1 >= argc) {
				std::cerr << "Missing value for --domain\n";
				return EXIT_FAILURE;
			}
			params.domains = argv[++i];
		} else if (arg.starts_with("--")) {
			std::cerr << "Unknown option for air-quality: " << arg << "\n";
			return EXIT_FAILURE;
		} else if (positional == 0) {
			const std::optional<double> lat = parse_finite_double(arg);
			if (!lat) {
				std::cerr << "Invalid latitude: " << arg << "\n";
				return EXIT_FAILURE;
			}
			params.latitude = *lat;
			++positional;
		} else if (positional == 1) {
			const std::optional<double> lon = parse_finite_double(arg);
			if (!lon) {
				std::cerr << "Invalid longitude: " << arg << "\n";
				return EXIT_FAILURE;
			}
			params.longitude = *lon;
			++positional;
		} else {
			std::cerr << "Unexpected extra argument for air-quality: " << arg << "\n";
			return EXIT_FAILURE;
		}
	}
	if (positional == 1) {
		std::cerr << "air-quality requires both <lat> and <lon> when specifying coordinates\n";
		return EXIT_FAILURE;
	}

	open_meteo::OpenMeteoClient client{open_meteo::OpenMeteoClient::Config{}};
	open_meteo::Result<open_meteo::AirQualityResponse> res = client.get_air_quality(params);
	if (!res) {
		std::cerr << "Error: " << res.error().message << "\n";
		return EXIT_FAILURE;
	}
	std::cout << "Air quality (" << res->latitude << ", " << res->longitude << ")\n";
	if (res->hourly && !res->hourly->time.empty()) {
		const auto pm25 = res->hourly->values.find("pm2_5");
		const auto aqi = res->hourly->values.find("us_aqi");
		const std::size_t rows = std::min<std::size_t>(4, res->hourly->time.size());
		for (std::size_t i = 0; i < rows; ++i) {
			std::cout << "  " << res->hourly->time[i];
			if (pm25 != res->hourly->values.end() && i < pm25->second.size()) {
				std::cout << "  pm2_5=" << pm25->second[i];
			}
			if (aqi != res->hourly->values.end() && i < aqi->second.size()) {
				std::cout << "  us_aqi=" << aqi->second[i];
			}
			std::cout << "\n";
		}
	}
	return EXIT_SUCCESS;
}

int run_geocode(int argc, char** argv) {
	if (argc < 3) {
		std::cerr << "geocode requires <query>\n";
		return EXIT_FAILURE;
	}
	open_meteo::GeocodingParams params;
	params.name = argv[2];
	params.count = 5;
	params.language = "en";
	for (int i = 3; i < argc; ++i) {
		const std::string_view arg(argv[i]);
		if (arg == "--country") {
			if (i + 1 >= argc) {
				std::cerr << "Missing value for --country\n";
				return EXIT_FAILURE;
			}
			params.country_code = argv[++i];
		} else if (arg == "--count") {
			if (i + 1 >= argc) {
				std::cerr << "Missing value for --count\n";
				return EXIT_FAILURE;
			}
			const std::optional<int> parsed = parse_positive_int(argv[++i]);
			if (!parsed) {
				std::cerr << "Invalid --count value (expected positive integer)\n";
				return EXIT_FAILURE;
			}
			params.count = *parsed;
		} else {
			std::cerr << "Unknown option for geocode: " << arg << "\n";
			return EXIT_FAILURE;
		}
	}

	open_meteo::OpenMeteoClient client{open_meteo::OpenMeteoClient::Config{}};
	open_meteo::Result<open_meteo::GeocodingResponse> res = client.get_geocoding(params);
	if (!res) {
		std::cerr << "Error: " << res.error().message << "\n";
		return EXIT_FAILURE;
	}
	for (const open_meteo::GeocodingResult& hit : res->results) {
		std::cout << "  " << hit.name << " (" << hit.country_code << ")  lat=" << hit.latitude
				  << "  lon=" << hit.longitude << "  tz=" << hit.timezone << "\n";
	}
	return EXIT_SUCCESS;
}

} // namespace

int main(int argc, char** argv) {
	if (argc < 2) {
		print_usage();
		return EXIT_SUCCESS;
	}
	const std::string_view cmd(argv[1]);
	if (cmd == "--help" || cmd == "-h") {
		print_usage();
		return EXIT_SUCCESS;
	}
	if (cmd == "forecast") {
		return run_forecast(argc, argv);
	}
	if (cmd == "batch") {
		return run_batch(argc, argv);
	}
	if (cmd == "air-quality") {
		return run_air_quality(argc, argv);
	}
	if (cmd == "geocode") {
		return run_geocode(argc, argv);
	}
	print_usage();
	return EXIT_FAILURE;
}
