#include "open_meteo/http_client.hpp"

#include <algorithm>
#include <chrono>
#include <curl/curl.h>
#include <limits>
#include <memory>

namespace open_meteo {
namespace {

bool is_absolute_url(std::string_view value) {
	const std::size_t end = value.find(':');
	if (end == std::string_view::npos || end == 0) {
		return false;
	}
	const char first = value.front();
	if ((first < 'a' || first > 'z') && (first < 'A' || first > 'Z')) {
		return false;
	}
	return value.substr(0, end).find_first_not_of(
			   "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+.-") ==
		   std::string_view::npos;
}

bool starts_with_scheme(std::string_view value, std::string_view scheme) {
	if (value.size() < scheme.size()) {
		return false;
	}
	for (std::size_t i = 0; i < scheme.size(); ++i) {
		const char c = value[i];
		const char lower = (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
		if (lower != scheme[i]) {
			return false;
		}
	}
	return true;
}

class CurlRuntime {
public:
	CurlRuntime() : status_(curl_global_init(CURL_GLOBAL_DEFAULT)) {}
	~CurlRuntime() {
		if (status_ == CURLE_OK) {
			curl_global_cleanup();
		}
	}
	CurlRuntime(const CurlRuntime&) = delete;
	CurlRuntime& operator=(const CurlRuntime&) = delete;
	[[nodiscard]] CURLcode status() const noexcept { return status_; }

private:
	CURLcode status_;
};

std::shared_ptr<const CurlRuntime> runtime() {
	static const std::shared_ptr<const CurlRuntime> value = std::make_shared<const CurlRuntime>();
	return value;
}

struct ResponseSink {
	HttpResponse response{};
	std::size_t limit;
	std::size_t received{0};
	bool overflowed{false};
};

// Libcurl's C stack must never unwind through a C++ allocation failure.
std::size_t write_callback(char* data, std::size_t size, std::size_t count,
						   void* userdata) noexcept {
	ResponseSink& sink = *static_cast<ResponseSink*>(userdata);
	if (size != 0 && count > std::numeric_limits<std::size_t>::max() / size) {
		return 0;
	}
	const std::size_t bytes = size * count;
	if (sink.limit > 0) {
		if (bytes > sink.limit - sink.received) {
			sink.overflowed = true;
			return 0;
		}
		sink.received += bytes;
	}
	try {
		sink.response.body.append(data, bytes);
	} catch (...) {
		return 0;
	}
	return bytes;
}

std::size_t header_callback(char* data, std::size_t size, std::size_t count,
							void* userdata) noexcept {
	ResponseSink& sink = *static_cast<ResponseSink*>(userdata);
	if (size != 0 && count > std::numeric_limits<std::size_t>::max() / size) {
		return 0;
	}
	const std::size_t bytes = size * count;
	try {
		const std::string_view line(data, bytes);
		if (line.starts_with("HTTP/")) {
			sink.response.headers.clear();
			sink.response.body.clear();
			return bytes;
		}
		const std::size_t colon = line.find(':');
		if (colon != std::string_view::npos) {
			const std::string_view raw = line.substr(colon + 1);
			const std::size_t start = raw.find_first_not_of(" \t\r\n");
			const std::size_t end = raw.find_last_not_of(" \t\r\n");
			const std::string_view value = start == std::string_view::npos
											   ? std::string_view{}
											   : raw.substr(start, end - start + 1);
			sink.response.headers.emplace_back(line.substr(0, colon), value);
		}
	} catch (...) {
		return 0;
	}
	return bytes;
}

bool invalid_header(std::string_view value) {
	return value.find_first_of(std::string_view{"\r\n\0", 3}) != std::string_view::npos;
}

// Automatic redirect handling hides intermediate bodies from the write callback.
// Let curl resolve Location and share the byte limit and timeout over all hops.
CURLcode perform_get(CURL* curl, std::chrono::seconds timeout, bool https, long& status) {
	using Clock = std::chrono::steady_clock;
	const Clock::time_point start = Clock::now();
	const std::chrono::milliseconds budget =
		std::min(timeout, std::chrono::seconds{std::numeric_limits<long>::max() / 1000});
	for (int redirects = 0;; ++redirects) {
		if (budget.count() > 0) {
			const std::chrono::milliseconds left =
				budget -
				std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
			if (left.count() <= 0) {
				return CURLE_OPERATION_TIMEDOUT;
			}
			const CURLcode timer =
				curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(left.count()));
			if (timer != CURLE_OK) {
				return timer;
			}
		}
		const CURLcode result = curl_easy_perform(curl);
		if (result != CURLE_OK) {
			return result;
		}
		const CURLcode info = curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
		if (info != CURLE_OK ||
			(status != 301 && status != 302 && status != 303 && status != 307 && status != 308)) {
			return info;
		}
		char* next = nullptr;
		const CURLcode location = curl_easy_getinfo(curl, CURLINFO_REDIRECT_URL, &next);
		if (location != CURLE_OK || !next) {
			return location;
		}
		if (redirects == 10) {
			return CURLE_TOO_MANY_REDIRECTS;
		}
		if (starts_with_scheme(next, "https://")) {
			https = true;
		} else if (https || !starts_with_scheme(next, "http://")) {
			return CURLE_UNSUPPORTED_PROTOCOL;
		}
		const CURLcode follow = curl_easy_setopt(curl, CURLOPT_URL, next);
		if (follow != CURLE_OK) {
			return follow;
		}
	}
}
} // namespace

struct HttpClient::Impl {
	// Kept alive until after this instance's easy handle has been closed.
	std::shared_ptr<const CurlRuntime> global{runtime()};
	HttpClientConfig config;
	CURL* curl{global->status() == CURLE_OK ? curl_easy_init() : nullptr};
	explicit Impl(HttpClientConfig value) : config(std::move(value)) {}
	~Impl() {
		if (curl != nullptr) {
			curl_easy_cleanup(curl);
		}
	}
	Impl(const Impl&) = delete;
	Impl& operator=(const Impl&) = delete;
};

HttpClient::HttpClient(HttpClientConfig config)
	: impl_(std::make_unique<Impl>(std::move(config))) {}
HttpClient::~HttpClient() = default;
HttpClient::HttpClient(HttpClient&&) noexcept = default;
HttpClient& HttpClient::operator=(HttpClient&&) noexcept = default;

Result<HttpResponse> HttpClient::get(std::string_view path) const {
	if (!impl_ || impl_->curl == nullptr) {
		return std::unexpected(Error::network("CURL not initialized"));
	}
	const HttpClientConfig& config = impl_->config;
	std::string url =
		is_absolute_url(path) ? std::string(path) : config.base_url + std::string(path);
	const bool https = starts_with_scheme(url, "https://");
	if ((!https && !starts_with_scheme(url, "http://")) || invalid_header(url) ||
		invalid_header(config.user_agent) || invalid_header(config.api_key) ||
		config.timeout < std::chrono::seconds::zero()) {
		return std::unexpected(Error::invalid_request("Invalid URL, header, or timeout"));
	}
	if (!config.api_key.empty()) {
		char* escaped = curl_easy_escape(impl_->curl, config.api_key.c_str(), 0);
		if (!escaped) {
			return std::unexpected(Error::network("Could not encode API key"));
		}
		const std::unique_ptr<char, decltype(&curl_free)> encoded(escaped, &curl_free);
		const std::size_t fragment = url.find('#');
		const std::size_t end = fragment == std::string::npos ? url.size() : fragment;
		const char separator = url.substr(0, end).contains('?') ? '&' : '?';
		url.insert(end, std::string(1, separator) + "apikey=" + encoded.get());
	}
	using Headers = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;
	const std::string accept = "Accept: application/json";
	const Headers headers(curl_slist_append(nullptr, accept.c_str()), &curl_slist_free_all);
	if (!headers) {
		return std::unexpected(Error::network("Could not allocate HTTP headers"));
	}
	ResponseSink sink{{}, config.max_response_bytes};
	CURL* curl = impl_->curl;
	curl_easy_reset(curl);
	const long verify = config.verify_ssl ? 1L : 0L;
	const bool configured =
		curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, https ? "https" : "http,https") == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &write_callback) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, &header_callback) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_HEADERDATA, &sink) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get()) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_USERAGENT, config.user_agent.c_str()) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "") == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, verify) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, verify * 2L) == CURLE_OK;
	if (!configured) {
		return std::unexpected(Error::network("libcurl rejected a required option"));
	}
	long status = 0;
	const CURLcode result = perform_get(curl, config.timeout, https, status);
	if (sink.overflowed) {
		return std::unexpected(
			Error::invalid_request("Response exceeded HttpClientConfig::max_response_bytes"));
	}
	if (result == CURLE_OPERATION_TIMEDOUT) {
		return std::unexpected(Error::timeout(curl_easy_strerror(result)));
	}
	if (result == CURLE_UNSUPPORTED_PROTOCOL || result == CURLE_URL_MALFORMAT ||
		result == CURLE_TOO_MANY_REDIRECTS) {
		return std::unexpected(Error::invalid_request(curl_easy_strerror(result)));
	}
	if (result != CURLE_OK) {
		return std::unexpected(Error::network(curl_easy_strerror(result)));
	}
	sink.response.status_code = static_cast<std::int16_t>(status);
	return std::move(sink.response);
}

const HttpClientConfig& HttpClient::config() const noexcept {
	if (impl_) {
		return impl_->config;
	}
	static const HttpClientConfig moved_from{.base_url = {}, .user_agent = {}, .api_key = {}};
	return moved_from;
}
} // namespace open_meteo
