#pragma once

#include "api.hpp"

namespace gui {

enum class QaConfigStatus { missing, invalid, ready };
inline constexpr std::chrono::milliseconds qaDefaultTimeout{125000};

struct QaSettings {
    QaConfigStatus status;
    std::chrono::milliseconds timeout;
    std::vector<std::string> environment;
};

QaSettings loadQaSettings(const std::filesystem::path& repository, const std::filesystem::path& explicitFile,
                          std::chrono::milliseconds timeout);
const char* qaConfigStatusName(QaConfigStatus status);
Response runQa(const AlgorithmExecutor& executor, const QaSettings& settings, const std::filesystem::path& data,
               const std::filesystem::path& run, const std::string& question);

}  // namespace gui
