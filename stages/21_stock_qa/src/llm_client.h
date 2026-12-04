#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace stockqa {

enum class LLMErrorKind {
    Configuration, Network, Timeout, Authentication, RateLimit, Server, Http,
    EmptyResponse, InvalidResponse,
};

class LLMError : public std::runtime_error {
public:
    explicit LLMError(LLMErrorKind kind);
    LLMErrorKind kind() const noexcept { return kind_; }
    bool canRetryResponse() const noexcept;

private:
    LLMErrorKind kind_;
};

class LLMClient {
public:
    virtual ~LLMClient() = default;
    virtual std::string complete(std::string_view systemPrompt, std::string_view userJson) = 0;
};

struct LLMConfig {
    std::string baseUrl;
    std::string apiKey;
    std::string model;

    static LLMConfig fromEnvironment();
};

class OpenAIClient final : public LLMClient {
public:
    explicit OpenAIClient(LLMConfig config);
    std::string complete(std::string_view systemPrompt, std::string_view userJson) override;

private:
    LLMConfig config_;
    std::string endpoint_;
    bool loopbackHttp_ = false;
    bool deepSeekOfficial_ = false;
};

}  // namespace stockqa
