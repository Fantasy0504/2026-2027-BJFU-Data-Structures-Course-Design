#pragma once

#include "llm_client.h"

#include <initializer_list>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace stockqa {

inline constexpr std::size_t MaxResponseBytes = 1024 * 1024;

[[noreturn]] inline void invalidResponse() {
    throw LLMError(LLMErrorKind::InvalidResponse);
}

inline nlohmann::json parseResponse(std::string_view text) {
    if (text.find_first_not_of(" \t\r\n") == std::string_view::npos) {
        throw LLMError(LLMErrorKind::EmptyResponse);
    }
    if (text.size() > MaxResponseBytes || text.find('\0') != std::string_view::npos) {
        invalidResponse();
    }

    using Json = nlohmann::json;
    std::vector<std::unordered_set<std::string>> keys;
    auto check = [&](int depth, Json::parse_event_t event, Json& value) {
        if (depth > 16) {
            invalidResponse();
        }
        switch (event) {
            case Json::parse_event_t::object_start:
                keys.emplace_back();
                break;
            case Json::parse_event_t::key:
                if (!keys.back().insert(value.get_ref<const std::string&>()).second) {
                    invalidResponse();
                }
                break;
            case Json::parse_event_t::object_end:
                keys.pop_back();
                break;
            default:
                break;
        }
        return true;
    };
    auto result = Json::parse(text.begin(), text.end(), check, false);
    if (result.is_discarded()) {
        invalidResponse();
    }
    return result;
}

inline void requireKeys(const nlohmann::json& value, std::initializer_list<std::string_view> keys) {
    if (!value.is_object() || value.size() != keys.size()) {
        invalidResponse();
    }
    for (const auto key : keys) {
        if (!value.contains(key)) {
            invalidResponse();
        }
    }
}

inline std::string_view readString(const nlohmann::json& value, std::size_t maxBytes) {
    if (!value.is_string()) {
        invalidResponse();
    }
    const auto& text = value.get_ref<const std::string&>();
    if (text.empty() || text.size() > maxBytes || text.find_first_of("\r\n\0", 0, 3) != std::string::npos) {
        invalidResponse();
    }
    return text;
}

}  // namespace stockqa
