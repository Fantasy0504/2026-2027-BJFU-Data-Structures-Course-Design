#include "llm_client.h"

#include "json_util.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <utility>

#include <curl/curl.h>

namespace stockqa {
namespace {

const char* errorText(LLMErrorKind kind) {
    switch (kind) {
        case LLMErrorKind::Configuration:
            return "请在环境变量中配置有效的 LLM_BASE_URL、LLM_API_KEY 和 LLM_MODEL";
        case LLMErrorKind::Network: return "模型网络请求失败";
        case LLMErrorKind::Timeout: return "模型请求超时";
        case LLMErrorKind::Authentication: return "模型鉴权失败，请检查 API Key 或服务权限（401/403）";
        case LLMErrorKind::RateLimit: return "模型服务限流（429）";
        case LLMErrorKind::Server: return "模型服务端错误（5xx）";
        case LLMErrorKind::Http: return "模型接口返回异常 HTTP 状态";
        case LLMErrorKind::EmptyResponse: return "模型返回空响应";
        case LLMErrorKind::InvalidResponse: return "模型响应未通过 JSON 或证据校验";
    }
    return "模型接口错误";
}

std::string readEnv(const char* key) {
    const auto* value = std::getenv(key);
    return value == nullptr ? std::string() : std::string(value);
}

class CurlRuntime {
public:
    CurlRuntime() {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
            throw LLMError(LLMErrorKind::Network);
        }
    }
    ~CurlRuntime() { curl_global_cleanup(); }
};

std::string urlPart(CURLU* url, CURLUPart part) {
    char* raw = nullptr;
    if (curl_url_get(url, part, &raw, 0) != CURLUE_OK) {
        throw LLMError(LLMErrorKind::Configuration);
    }
    const std::unique_ptr<char, decltype(&curl_free)> value(raw, &curl_free);
    return std::string(value.get());
}

using Headers = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;

void appendHeader(Headers& headers, const char* field) {
    auto* updated = curl_slist_append(headers.get(), field);
    if (updated == nullptr) {
        throw LLMError(LLMErrorKind::Network);
    }
    headers.release();
    headers.reset(updated);
}

struct ResponseBuffer {
    std::string body;
    bool tooLarge = false;
};

std::size_t receiveBody(char* bytes, std::size_t size, std::size_t count, void* data) noexcept {
    auto& response = *static_cast<ResponseBuffer*>(data);
    if (size != 0 && count > (MaxResponseBytes - response.body.size()) / size) {
        response.tooLarge = true;
        return 0;
    }
    try {
        const auto length = size * count;
        response.body.append(bytes, length);
        return length;
    } catch (...) {
        return 0;
    }
}

template<typename T>
void setOption(CURL* curl, CURLoption option, T value) {
    if (curl_easy_setopt(curl, option, value) != CURLE_OK) {
        throw LLMError(LLMErrorKind::Network);
    }
}

void checkStatus(long code) {
    if (code == 401 || code == 403) {
        throw LLMError(LLMErrorKind::Authentication);
    }
    if (code == 429) {
        throw LLMError(LLMErrorKind::RateLimit);
    }
    if (code >= 500 && code < 600) {
        throw LLMError(LLMErrorKind::Server);
    }
    if (code < 200 || code >= 300) {
        throw LLMError(LLMErrorKind::Http);
    }
}

}  // namespace

LLMError::LLMError(LLMErrorKind kind) : std::runtime_error(errorText(kind)), kind_(kind) {}

bool LLMError::canRetryResponse() const noexcept {
    return kind_ == LLMErrorKind::InvalidResponse || kind_ == LLMErrorKind::EmptyResponse;
}

LLMConfig LLMConfig::fromEnvironment() {
    return {readEnv("LLM_BASE_URL"), readEnv("LLM_API_KEY"), readEnv("LLM_MODEL")};
}

OpenAIClient::OpenAIClient(LLMConfig config) : config_(std::move(config)) {
    if (config_.baseUrl.empty() || config_.baseUrl.find_first_of("?#") != std::string::npos
        || config_.model.find_first_not_of(" \t\r\n") == std::string::npos || config_.apiKey.empty()
        || !std::all_of(config_.apiKey.begin(), config_.apiKey.end(),
                        [](char ch) { return ch >= '!' && ch <= '~'; })) {
        throw LLMError(LLMErrorKind::Configuration);
    }

    static const CurlRuntime runtime;
    const std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> url(curl_url(), &curl_url_cleanup);
    if (!url || curl_url_set(url.get(), CURLUPART_URL, config_.baseUrl.c_str(), CURLU_DISALLOW_USER) != CURLUE_OK) {
        throw LLMError(LLMErrorKind::Configuration);
    }
    const auto scheme = urlPart(url.get(), CURLUPART_SCHEME);
    const auto host = urlPart(url.get(), CURLUPART_HOST);
    deepSeekOfficial_ = scheme == "https" && host == "api.deepseek.com";
    loopbackHttp_ = scheme == "http" && (host == "localhost" || host == "127.0.0.1" || host == "[::1]");
    if (scheme != "https" && !loopbackHttp_) {
        throw LLMError(LLMErrorKind::Configuration);
    }

    auto path = urlPart(url.get(), CURLUPART_PATH);
    const auto last = path.find_last_not_of('/');
    path.resize(last == std::string::npos ? 0 : last + 1);
    constexpr std::string_view segment = "/chat/completions";
    if (path.size() >= segment.size() && std::string_view(path).substr(path.size() - segment.size()) == segment) {
        throw LLMError(LLMErrorKind::Configuration);
    }
    path.append(segment);
    if (curl_url_set(url.get(), CURLUPART_PATH, path.c_str(), 0) != CURLUE_OK) {
        throw LLMError(LLMErrorKind::Configuration);
    }
    endpoint_ = urlPart(url.get(), CURLUPART_URL);
}

std::string OpenAIClient::complete(std::string_view systemPrompt, std::string_view userJson) {
    using nlohmann::json;
    auto payload = json{
        {"model", config_.model},
        {"stream", false},
        {"messages", json::array({
            {{"role", "system"}, {"content", systemPrompt}},
            {{"role", "user"}, {"content", userJson}},
        })},
    };
    if (deepSeekOfficial_) {
        payload["response_format"] = {{"type", "json_object"}};
        payload["thinking"] = {{"type", "disabled"}};
        payload["temperature"] = 0;
    }
    const auto request = payload.dump();
    ResponseBuffer response;
    Headers headers(nullptr, &curl_slist_free_all);
    appendHeader(headers, "Content-Type: application/json");
    const auto authorization = "Authorization: Bearer " + config_.apiKey;
    appendHeader(headers, authorization.c_str());
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(curl_easy_init(), &curl_easy_cleanup);
    if (!handle) {
        throw LLMError(LLMErrorKind::Network);
    }
    auto* curl = handle.get();
    setOption(curl, CURLOPT_URL, endpoint_.c_str());
    setOption(curl, CURLOPT_HTTPHEADER, headers.get());
    setOption(curl, CURLOPT_PROTOCOLS_STR, loopbackHttp_ ? "http" : "https");
    setOption(curl, CURLOPT_FOLLOWLOCATION, 0L);
    setOption(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    setOption(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    if (loopbackHttp_) {
        setOption(curl, CURLOPT_NOPROXY, "*");
    }
    setOption(curl, CURLOPT_NOSIGNAL, 1L);
    setOption(curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    setOption(curl, CURLOPT_TIMEOUT_MS, 30000L);
    setOption(curl, CURLOPT_POSTFIELDS, request.c_str());
    setOption(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.size()));
    setOption(curl, CURLOPT_WRITEFUNCTION, &receiveBody);
    setOption(curl, CURLOPT_WRITEDATA, &response);

    const auto result = curl_easy_perform(curl);
    long status = 0;
    if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) {
        throw LLMError(LLMErrorKind::Network);
    }
    if (status != 0) {
        checkStatus(status);
    }
    if (result == CURLE_OPERATION_TIMEDOUT) {
        throw LLMError(LLMErrorKind::Timeout);
    }
    if (response.tooLarge) {
        invalidResponse();
    }
    if (result != CURLE_OK || status == 0) {
        throw LLMError(LLMErrorKind::Network);
    }

    const auto body = parseResponse(response.body);
    if (!body.is_object() || !body.contains("choices") || !body["choices"].is_array()
        || body["choices"].empty() || !body["choices"][0].is_object()) {
        invalidResponse();
    }
    const auto& choice = body["choices"][0];
    if (!choice.contains("message") || !choice["message"].is_object()
        || !choice["message"].contains("content")) {
        invalidResponse();
    }
    const auto& content = choice["message"]["content"];
    if (content.is_null() || (content.is_string()
                             && content.get_ref<const std::string&>().find_first_not_of(" \t\r\n")
                                    == std::string::npos)) {
        throw LLMError(LLMErrorKind::EmptyResponse);
    }
    if (!content.is_string()) {
        invalidResponse();
    }
    return content.get<std::string>();
}

}  // namespace stockqa
