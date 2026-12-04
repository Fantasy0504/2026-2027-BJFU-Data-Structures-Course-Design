#pragma once

#include "algorithm_executor.hpp"

#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace gui {

using Json = nlohmann::json;

struct Request {
    std::string method;
    std::string path;
    std::string query;
    std::string body;
};

struct Response {
    int status;
    Json payload;
    std::string allow;
};

Response success(Json data, Json metrics = nullptr);
Response failure(int status, std::string code, std::string message, Json metrics = nullptr);
Json checkedExecutionMetrics(Stage stage, const Execution& execution);

class ApiError : public std::runtime_error {
public:
    ApiError(int httpStatus, std::string errorCode, std::string message, Json executionMetrics = nullptr)
        : std::runtime_error(std::move(message)), status(httpStatus), code(std::move(errorCode)),
          metrics(std::move(executionMetrics)) {}

    int status;
    std::string code;
    Json metrics;
};

class StockStore;
struct QaSettings;

class Api {
public:
    Api(std::filesystem::path data, std::filesystem::path work, AlgorithmExecutor executor, QaSettings qa);
    ~Api();
    Response handle(const Request& request) const;

private:
    std::unique_ptr<StockStore> data_;
};

}  // namespace gui
