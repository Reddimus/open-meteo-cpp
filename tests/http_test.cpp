// Runs the real libcurl transport and OpenMeteoClient against a loopback HTTP server.

#include "open_meteo/client.hpp"
#include "open_meteo/http_client.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;

#ifdef _WIN32
using Socket = SOCKET;
using AddressLength = int;
constexpr Socket kInvalidSocket = INVALID_SOCKET;
constexpr int kShutdownBoth = SD_BOTH;
void close_socket(Socket socket) {
	(void)::closesocket(socket);
}
void initialize_sockets() {
	struct Winsock {
		Winsock() {
			WSADATA data{};
			if (::WSAStartup(MAKEWORD(2, 2), &data) != 0) {
				throw std::runtime_error("WSAStartup() failed");
			}
		}
		~Winsock() { (void)::WSACleanup(); }
	};
	static const Winsock initialized;
}
#else
using Socket = int;
using AddressLength = socklen_t;
constexpr Socket kInvalidSocket = -1;
constexpr int kShutdownBoth = SHUT_RDWR;
void close_socket(Socket socket) {
	(void)::close(socket);
}
void initialize_sockets() {}
#endif
using SocketIoResult = decltype(::recv(Socket{}, nullptr, 0, 0));

class NoProxyEnvironment : public testing::Environment {
	void SetUp() override {
#ifdef _WIN32
		(void)::_putenv_s("NO_PROXY", "127.0.0.1");
		(void)::_putenv_s("no_proxy", "127.0.0.1");
#else
		(void)::setenv("NO_PROXY", "127.0.0.1", 1);
		(void)::setenv("no_proxy", "127.0.0.1", 1);
#endif
	}
};
[[maybe_unused]] testing::Environment* const kNoProxy =
	testing::AddGlobalTestEnvironment(new NoProxyEnvironment);

struct RecordedRequest {
	std::string method;
	std::string target;
	std::map<std::string, std::string> headers; // lower-case names
	std::string body;
};

/// Accepts connections on 127.0.0.1, records each request, and replies from a
/// sequence of canned responses (repeating the last entry once exhausted).
class LoopbackServer {
public:
	explicit LoopbackServer(std::string response)
		: LoopbackServer(std::vector<std::string>{std::move(response)}) {}

	explicit LoopbackServer(std::vector<std::string> responses) : responses_(std::move(responses)) {
		initialize_sockets();
		listener_ = ::socket(AF_INET, SOCK_STREAM, 0);
		sockaddr_in address{};
		address.sin_family = AF_INET;
		address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		address.sin_port = 0;
		if (listener_ == kInvalidSocket ||
			::bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
			::listen(listener_, 8) != 0) {
			return;
		}
		AddressLength length = sizeof(address);
		::getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &length);
		port_ = ntohs(address.sin_port);
		thread_ = std::thread([this] { serve(); });
	}

	~LoopbackServer() {
		stopping_ = true;
		if (listener_ != kInvalidSocket) {
			::shutdown(listener_, kShutdownBoth);
			close_socket(listener_);
		}
		if (thread_.joinable()) {
			thread_.join();
		}
	}

	LoopbackServer(const LoopbackServer&) = delete;
	LoopbackServer& operator=(const LoopbackServer&) = delete;

	[[nodiscard]] std::string origin_url() const {
		return "http://127.0.0.1:" + std::to_string(port_);
	}

	[[nodiscard]] std::string base_url() const { return origin_url() + "/v1"; }

	[[nodiscard]] std::size_t request_count() const {
		const std::scoped_lock lock(mutex_);
		return requests_.size();
	}

	[[nodiscard]] RecordedRequest last() const {
		const std::scoped_lock lock(mutex_);
		return requests_.empty() ? RecordedRequest{} : requests_.back();
	}

private:
	void serve() {
		while (!stopping_) {
			const Socket connection = ::accept(listener_, nullptr, nullptr);
			if (connection == kInvalidSocket) {
				return;
			}
			handle(connection);
			close_socket(connection);
		}
	}

	void handle(Socket connection) {
		std::string data;
		std::array<char, 4096> buffer{};
		std::size_t header_end = std::string::npos;
		while ((header_end = data.find("\r\n\r\n")) == std::string::npos) {
			const SocketIoResult received =
				::recv(connection, buffer.data(), static_cast<int>(buffer.size()), 0);
			if (received <= 0) {
				return;
			}
			data.append(buffer.data(), static_cast<std::size_t>(received));
		}

		RecordedRequest request;
		const std::string head = data.substr(0, header_end);
		const std::size_t line_end = head.find("\r\n");
		const std::string request_line = head.substr(0, line_end);
		request.method = request_line.substr(0, request_line.find(' '));
		const std::size_t target_start = request.method.size() + 1;
		request.target = request_line.substr(target_start, request_line.rfind(' ') - target_start);
		std::size_t position = line_end == std::string::npos ? head.size() : line_end + 2;
		while (position < head.size()) {
			const std::size_t next = std::min(head.find("\r\n", position), head.size());
			const std::string line = head.substr(position, next - position);
			const std::size_t colon = line.find(':');
			if (colon != std::string::npos) {
				std::string name = line.substr(0, colon);
				std::transform(name.begin(), name.end(), name.begin(),
							   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				const std::size_t val_pos = line.find_first_not_of(' ', colon + 1);
				request.headers[name] =
					val_pos == std::string::npos ? std::string{} : line.substr(val_pos);
			}
			position = next + 2;
		}

		const std::size_t length = request.headers.contains("content-length")
									   ? std::stoul(request.headers["content-length"])
									   : 0;
		request.body = data.substr(header_end + 4);
		while (request.body.size() < length) {
			const SocketIoResult received =
				::recv(connection, buffer.data(), static_cast<int>(buffer.size()), 0);
			if (received <= 0) {
				break;
			}
			request.body.append(buffer.data(), static_cast<std::size_t>(received));
		}
		std::size_t index = 0;
		{
			const std::scoped_lock lock(mutex_);
			index = requests_.size();
			requests_.push_back(request);
		}

		const std::string& reply =
			responses_.empty() ? std::string{} : responses_[std::min(index, responses_.size() - 1)];
		if (reply.empty()) {
			while (!stopping_) {
				std::this_thread::sleep_for(10ms);
			}
			return;
		}
#ifdef SO_NOSIGPIPE
		const int no_sigpipe = 1;
		(void)::setsockopt(connection, SOL_SOCKET, SO_NOSIGPIPE, &no_sigpipe, sizeof(no_sigpipe));
#endif
#ifdef MSG_NOSIGNAL
		constexpr int kSendFlags = MSG_NOSIGNAL;
#else
		constexpr int kSendFlags = 0;
#endif
		std::size_t sent = 0;
		while (sent < reply.size()) {
			const int chunk = static_cast<int>(std::min(reply.size() - sent, std::size_t{65536}));
			const SocketIoResult written =
				::send(connection, reply.data() + sent, chunk, kSendFlags);
			if (written <= 0) {
				return;
			}
			sent += static_cast<std::size_t>(written);
		}
	}

	std::vector<std::string> responses_;
	Socket listener_{kInvalidSocket};
	std::uint16_t port_{0};
	std::atomic<bool> stopping_{false};
	std::thread thread_;
	mutable std::mutex mutex_;
	std::vector<RecordedRequest> requests_;
};

std::string http_response(int status, std::string_view body, std::string_view extra = {}) {
	return "HTTP/1.1 " + std::to_string(status) +
		   " Status\r\nContent-Length: " + std::to_string(body.size()) +
		   "\r\nConnection: close\r\n" + std::string(extra) + "\r\n" + std::string(body);
}

TEST(HttpClient, PreservesBodyAndEmptyHeaders) {
	LoopbackServer server(http_response(200, "hello", "X-Empty:   \r\n"));
	open_meteo::HttpClient client({.base_url = server.base_url()});
	const open_meteo::Result<open_meteo::HttpResponse> result = client.get("/weather");
	ASSERT_TRUE(result);
	EXPECT_EQ(result->body, "hello");
	EXPECT_EQ(result->headers.back().second, "");
}

TEST(HttpClient, BoundsDecompressedResponses) {
	LoopbackServer server(http_response(200, "12345"));
	open_meteo::HttpClient client({.base_url = server.base_url(), .max_response_bytes = 4});
	const open_meteo::Result<open_meteo::HttpResponse> result = client.get("/weather");
	ASSERT_FALSE(result);
	EXPECT_EQ(result.error().code, open_meteo::ErrorCode::InvalidRequest);
}

TEST(HttpClient, ZeroBodyLimitAllowsLargerResponses) {
	LoopbackServer server(http_response(200, "12345"));
	open_meteo::HttpClient client({.base_url = server.base_url(), .max_response_bytes = 0});
	ASSERT_TRUE(client.get("/weather"));
}

TEST(HttpClient, EncodesApiKeysAndSupportsAbsoluteUrls) {
	LoopbackServer server(http_response(200, "{}"));
	open_meteo::HttpClient client({.base_url = "", .api_key = "a&b=1"});
	std::string url = server.base_url() + "/weather?x=1";
	url.replace(0, 4, "HTTP");
	ASSERT_TRUE(client.get(url));
	EXPECT_EQ(server.last().target, "/v1/weather?x=1&apikey=a%26b%3D1");
}

TEST(HttpClient, RejectsMovedFromClientsAndNonHttpProtocols) {
	open_meteo::HttpClient first({.base_url = ""});
	open_meteo::HttpClient second(std::move(first));
	EXPECT_FALSE(first.get("/weather"));
	EXPECT_TRUE(first.config().base_url.empty());
	EXPECT_FALSE(second.get("file:///etc/hosts"));
	EXPECT_FALSE(second.get(std::string("http://example.com/\0ignored", 27)));
}

TEST(HttpClient, RelativeQueriesMayContainUrls) {
	LoopbackServer server(http_response(200, "{}"));
	open_meteo::HttpClient client({.base_url = server.base_url()});
	ASSERT_TRUE(client.get("/weather?reference=https://example.com"));
	EXPECT_EQ(server.last().target, "/v1/weather?reference=https://example.com");
}

TEST(HttpClient, DiscardsRedirectResponseBodyAcrossHops) {
	LoopbackServer server(std::vector<std::string>{
		http_response(302, "<html><body>302 Found</body></html>", "Location: /v1/final\r\n"),
		http_response(200, R"({"latitude":40.71,"longitude":-74.0})"),
	});
	open_meteo::HttpClient client({.base_url = server.base_url()});
	const open_meteo::Result<open_meteo::HttpResponse> result = client.get("/redirect");
	ASSERT_TRUE(result.has_value()) << (result ? "" : result.error().message);
	EXPECT_EQ(result->status_code, 200);
	EXPECT_EQ(result->body, R"({"latitude":40.71,"longitude":-74.0})");
	EXPECT_EQ(server.request_count(), 2U);
}

TEST(HttpClient, RedirectsShareTheDecompressedBodyLimit) {
	for (const std::size_t limit : {5U, 6U, 0U}) {
		LoopbackServer server(std::vector<std::string>{
			http_response(302, "ab", "Location: /v1/second\r\n"),
			http_response(307, "cd", "Location: final\r\n"),
			http_response(200, "ef"),
		});
		open_meteo::HttpClient client({.base_url = server.base_url(), .max_response_bytes = limit});
		const open_meteo::Result<open_meteo::HttpResponse> result = client.get("/first");
		if (limit == 5) {
			ASSERT_FALSE(result);
			EXPECT_EQ(result.error().code, open_meteo::ErrorCode::InvalidRequest);
		} else {
			ASSERT_TRUE(result);
			EXPECT_EQ(result->body, "ef");
		}
		EXPECT_EQ(server.last().target, "/v1/final");
	}
}

TEST(HttpClient, MalformedPortsAndBlockedRedirectsAreNotRetried) {
	LoopbackServer server(http_response(302, "", "Location: ftp://127.0.0.1/x\r\n"));
	open_meteo::HttpClient client({.base_url = server.base_url()});
	for (const char* url : {"http://127.0.0.1:invalid/", "/redirect"}) {
		const open_meteo::Result<open_meteo::HttpResponse> result =
			open_meteo::with_retry([&] { return client.get(url); }, {});
		ASSERT_FALSE(result);
		EXPECT_EQ(result.error().code, open_meteo::ErrorCode::InvalidRequest);
	}
	EXPECT_EQ(server.request_count(), 1U);
}

TEST(HttpClient, RejectsControlCharsInUrlBeforeNetworkCall) {
	LoopbackServer server(http_response(200, "{}"));
	open_meteo::HttpClient client({.base_url = server.base_url(), .api_key = "good"});
	const open_meteo::Result<open_meteo::HttpResponse> crlf =
		client.get("/weather\r\nX-Injected: 1");
	ASSERT_FALSE(crlf.has_value());
	EXPECT_EQ(crlf.error().code, open_meteo::ErrorCode::InvalidRequest);
	const open_meteo::Result<open_meteo::HttpResponse> malformed =
		client.get("HTTPS:/127.0.0.1/weather");
	ASSERT_FALSE(malformed);
	EXPECT_EQ(malformed.error().code, open_meteo::ErrorCode::InvalidRequest);
	EXPECT_EQ(server.request_count(), 0U);
}

TEST(OpenMeteoClientEndToEnd, ResolvesMarineAndCustomerEndpointsWithoutDoublePrefix) {
	EXPECT_EQ(open_meteo::url::kMarine, "https://marine-api.open-meteo.com/v1/marine");

	open_meteo::OpenMeteoClient::Config cfg;
	cfg.use_customer_endpoints = true;
	open_meteo::OpenMeteoClient client(cfg);
	EXPECT_EQ(client.resolve_endpoint_url(open_meteo::url::kForecast),
			  "https://customer-api.open-meteo.com/v1/forecast");
	EXPECT_EQ(client.resolve_endpoint_url(open_meteo::url::kMarine),
			  "https://customer-marine-api.open-meteo.com/v1/marine");
	EXPECT_EQ(client.resolve_endpoint_url("https://customer-api.open-meteo.com/v1/forecast"),
			  "https://customer-api.open-meteo.com/v1/forecast");
}

TEST(OpenMeteoClientEndToEnd, EveryRetryAcquiresRateLimitToken) {
	// Two 503 responses followed by 200 OK => requires 3 total tokens.
	LoopbackServer ok_server(std::vector<std::string>{
		http_response(503, R"({"error":true,"reason":"busy"})"),
		http_response(503, R"({"error":true,"reason":"busy"})"),
		http_response(200, R"({"latitude":40.71,"longitude":-74.0})"),
	});

	open_meteo::OpenMeteoClient::Config pass_cfg;
	pass_cfg.base_url_override = ok_server.origin_url();
	pass_cfg.http.api_key = "key+1/2";
	pass_cfg.rate_limit = {.max_tokens = 3,
						   .refill_interval = std::chrono::hours{1},
						   .initial_tokens = 3,
						   .max_wait = std::chrono::milliseconds::zero()};
	pass_cfg.retry = {.initial_delay = std::chrono::milliseconds{1},
					  .max_delay = std::chrono::milliseconds{2},
					  .jitter_factor = 0.0,
					  .max_attempts = 3};

	open_meteo::OpenMeteoClient pass_client(pass_cfg);
	open_meteo::ForecastParams params;
	params.latitude = 40.71;
	params.longitude = -74.0;
	const open_meteo::Result<open_meteo::ForecastResponse> ok = pass_client.get_forecast(params);
	ASSERT_TRUE(ok.has_value()) << (ok ? "" : ok.error().message);
	EXPECT_EQ(ok_server.request_count(), 3U);
	EXPECT_NE(ok_server.last().target.find("apikey=key%2B1%2F2"), std::string::npos);

	// Now give only 2 tokens with 0ms max_wait: 3rd attempt MUST fail with RateLimited!
	LoopbackServer limit_server(std::vector<std::string>{
		http_response(503, R"({"error":true,"reason":"busy"})"),
		http_response(503, R"({"error":true,"reason":"busy"})"),
		http_response(200, R"({"latitude":40.71,"longitude":-74.0})"),
	});
	open_meteo::OpenMeteoClient::Config fail_cfg = pass_cfg;
	fail_cfg.base_url_override = limit_server.origin_url();
	fail_cfg.rate_limit.initial_tokens = 2;
	open_meteo::OpenMeteoClient fail_client(fail_cfg);
	const open_meteo::Result<open_meteo::ForecastResponse> limited =
		fail_client.get_forecast(params);
	ASSERT_FALSE(limited.has_value());
	EXPECT_EQ(limited.error().code, open_meteo::ErrorCode::RateLimited);
	EXPECT_EQ(limit_server.request_count(), 2U);
}

TEST(OpenMeteoClientEndToEnd, BatchForecastDecodesMultiCoordinateJsonArray) {
	LoopbackServer server(http_response(
		200,
		R"([{"latitude":40.71,"longitude":-74.0,"current":{"time":1797239700,"temperature_2m":8.0}},
				 {"latitude":52.52,"longitude":13.41,"location_id":1,"current":{"time":1797239700,"temperature_2m":3.5}}])"));
	open_meteo::OpenMeteoClient::Config cfg;
	cfg.base_url_override = server.origin_url();
	open_meteo::OpenMeteoClient client(cfg);

	open_meteo::ForecastParams params;
	params.latitudes = {40.71, 52.52};
	params.longitudes = {-74.0, 13.41};
	params.current = std::vector<std::string>{"temperature_2m"};
	params.timeformat = "unixtime";

	const open_meteo::Result<std::vector<open_meteo::ForecastResponse>> res =
		client.get_forecast_batch(params);
	ASSERT_TRUE(res.has_value()) << (res ? "" : res.error().message);
	ASSERT_EQ(res->size(), 2U);
	EXPECT_DOUBLE_EQ((*res)[0].current->values.at("temperature_2m").front(), 8.0);
	EXPECT_DOUBLE_EQ((*res)[1].current->values.at("temperature_2m").front(), 3.5);
	EXPECT_NE(server.last().target.find("/v1/forecast?latitude=40.71,52.52&longitude=-74,13.41"),
			  std::string::npos);
}

TEST(OpenMeteoClientEndToEnd, SingleLocationCanUseAListOnEitherAxis) {
	LoopbackServer server(http_response(200, R"({"latitude":40.71,"longitude":-74.0})"));
	open_meteo::OpenMeteoClient::Config cfg;
	cfg.base_url_override = server.origin_url();
	open_meteo::OpenMeteoClient client(cfg);
	for (const bool lat_list : {true, false}) {
		open_meteo::ForecastParams params;
		params.latitude = lat_list ? 99.0 : 40.71;
		params.longitude = lat_list ? -74.0 : -200.0;
		if (lat_list) {
			params.latitudes = {40.71};
		} else {
			params.longitudes = {-74.0};
		}
		ASSERT_TRUE(client.get_forecast(params));
		EXPECT_NE(server.last().target.find("latitude=40.71&longitude=-74"), std::string::npos);
	}
}

TEST(OpenMeteoClientEndToEnd, RejectsInvalidParamsWithoutNetworkCallOrTokenBurn) {
	LoopbackServer server(http_response(200, R"({"latitude":40.71,"longitude":-74.0})"));
	open_meteo::OpenMeteoClient::Config cfg;
	cfg.base_url_override = server.origin_url();
	cfg.rate_limit = {.max_tokens = 1,
					  .refill_interval = std::chrono::hours{1},
					  .initial_tokens = 1,
					  .max_wait = std::chrono::milliseconds::zero()};
	open_meteo::OpenMeteoClient client(cfg);

	open_meteo::ForecastParams nan_lat;
	nan_lat.latitude = std::numeric_limits<double>::quiet_NaN();
	nan_lat.longitude = -74.0;
	const open_meteo::Result<open_meteo::ForecastResponse> r1 = client.get_forecast(nan_lat);
	ASSERT_FALSE(r1.has_value());
	EXPECT_EQ(r1.error().code, open_meteo::ErrorCode::InvalidRequest);

	open_meteo::ForecastParams oob_lon;
	oob_lon.latitude = 40.71;
	oob_lon.longitude = 181.0;
	const open_meteo::Result<open_meteo::ForecastResponse> r2 = client.get_forecast(oob_lon);
	ASSERT_FALSE(r2.has_value());
	EXPECT_EQ(r2.error().code, open_meteo::ErrorCode::InvalidRequest);

	open_meteo::ForecastParams mismatch;
	mismatch.latitudes = {40.71, 52.52};
	mismatch.longitudes = {-74.0};
	const open_meteo::Result<std::vector<open_meteo::ForecastResponse>> r3 =
		client.get_forecast_batch(mismatch);
	ASSERT_FALSE(r3.has_value());
	EXPECT_EQ(r3.error().code, open_meteo::ErrorCode::InvalidRequest);

	open_meteo::ForecastParams multi_to_single;
	multi_to_single.latitudes = {40.71, 52.52};
	multi_to_single.longitudes = {-74.0, 13.41};
	const open_meteo::Result<open_meteo::ForecastResponse> r4 =
		client.get_forecast(multi_to_single);
	ASSERT_FALSE(r4.has_value());
	EXPECT_EQ(r4.error().code, open_meteo::ErrorCode::InvalidRequest);

	open_meteo::ForecastParams inf_tilt;
	inf_tilt.latitude = 40.71;
	inf_tilt.longitude = -74.0;
	inf_tilt.tilt = std::numeric_limits<double>::infinity();
	const open_meteo::Result<open_meteo::ForecastResponse> r5 = client.get_forecast(inf_tilt);
	ASSERT_FALSE(r5.has_value());
	EXPECT_EQ(r5.error().code, open_meteo::ErrorCode::InvalidRequest);

	// None of the invalid requests hit the server or burned the single token.
	EXPECT_EQ(server.request_count(), 0U);
	open_meteo::ForecastParams valid;
	valid.latitude = 40.71;
	valid.longitude = -74.0;
	const open_meteo::Result<open_meteo::ForecastResponse> ok = client.get_forecast(valid);
	ASSERT_TRUE(ok.has_value()) << (ok ? "" : ok.error().message);
	EXPECT_EQ(server.request_count(), 1U);
}

TEST(OpenMeteoClientEndToEnd, ElevationAllowsMultiCoordinateRequests) {
	LoopbackServer server(http_response(200, R"({"elevation":[32.0,38.0]})"));
	open_meteo::OpenMeteoClient::Config cfg;
	cfg.base_url_override = server.origin_url();
	open_meteo::OpenMeteoClient client(cfg);

	open_meteo::ElevationParams params;
	params.latitudes = {40.71, 52.52};
	params.longitudes = {-74.0, 13.41};
	const open_meteo::Result<open_meteo::ElevationResponse> res = client.get_elevation(params);
	ASSERT_TRUE(res.has_value()) << (res ? "" : res.error().message);
	ASSERT_EQ(res->elevation.size(), 2U);
	EXPECT_DOUBLE_EQ(res->elevation[1], 38.0);
}

} // namespace
