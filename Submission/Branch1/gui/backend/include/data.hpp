#pragma once

#include "api.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace gui {

struct StockFilter {
    std::string query;
    std::string city;
    std::string industry;
    std::string exchange;
};

struct Pagination {
    std::size_t page;
    std::size_t pageSize;
    std::size_t offset() const { return (page - 1) * pageSize; }
};

struct HistoryRange {
    std::string from;
    std::string to;
};

struct TradingFilter {
    std::string date;
    std::string city;
    std::string industryCode;
};

struct GraphSelection {
    std::string entity;
    std::optional<std::size_t> id;
    std::optional<std::size_t> relation;
};

class StockStore {
public:
    StockStore(std::filesystem::path data, std::filesystem::path work, AlgorithmExecutor executor, QaSettings qa);
    ~StockStore();

    Json info() const;
    Json modules() const;
    Json list(const StockFilter& filter, Pagination pagination) const;
    Json get(const std::string& code) const;
    Json history(const std::string& code, const HistoryRange& range, Pagination pagination) const;
    Response position(std::size_t pos, Pagination pagination) const;
    Response search(Stage stage, const std::string& query, Pagination pagination) const;
    Json tradingOptions() const;
    Response trading(Stage stage, const TradingFilter& filter, Pagination pagination) const;
    Response parallel(Stage stage, int tradeId) const;
    Response graphText(Stage stage, const std::vector<std::string>& lines) const;
    Json graphEntities(const std::string& query, Pagination pagination) const;
    Response graphNeighbors(const GraphSelection& selection, Pagination pagination) const;
    Response graphRecommendations(const std::string& entity, Pagination pagination) const;
    Json qaStatus() const;
    Response ask(const std::string& question) const;
    Response erase(const std::string& code);
    Response rename(const std::string& code, const std::string& companyName);
    Json reset();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

bool validStockCode(const std::string& value);
bool validDate(const std::string& value);
bool validText(const std::string& value, bool allowTab = false);
bool validTradingToken(const std::string& value);

}  // namespace gui
