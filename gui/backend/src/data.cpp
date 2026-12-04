#include "data.hpp"
#include "knowledge_graph.hpp"
#include "parallel_analysis.hpp"
#include "qa.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <fcntl.h>
#include <fstream>
#include <mutex>
#include <optional>
#include <set>
#include <shared_mutex>
#include <string_view>
#include <sys/file.h>
#include <sys/utsname.h>
#include <unistd.h>
#include <vector>

namespace gui {
namespace {

namespace fs = std::filesystem;

enum FieldIndex : std::size_t { codeField, shortNameField, englishNameField, industryCodeField,
                               industryField, subIndustryField, exchangeField, companyNameField };

struct FieldNames {
    std::string_view file;
    std::string_view print;
    const char* json;
};

constexpr std::array<FieldNames, 18> fieldNames{{
    {"CODE", "股票代码", "code"}, {"股票简称", "股票简称", "shortName"},
    {"英文名", "英文名", "englishName"}, {"行业编码", "行业编码", "industryCode"},
    {"行业大类", "一级门类", "industry"}, {"行业二级类", "二级门类", "subIndustry"},
    {"上市交易所", "上市交易所", "exchange"}, {"机构名称", "公司全称", "companyName"},
    {"上市日期", "上市日期", "listingDate"}, {"省份", "省份", "province"},
    {"城市", "城市", "city"}, {"法人", "法人", "legalRepresentative"},
    {"地址", "地址", "address"}, {"网址", "网址", "website"}, {"邮箱", "邮箱", "email"},
    {"电话", "电话", "phone"}, {"主营业务", "主营业务", "mainBusiness"},
    {"经营范围", "经营范围", "businessScope"},
}};

constexpr std::size_t cityField = 10;
using Stock = std::array<std::string, fieldNames.size()>;
using Stocks = std::vector<Stock>;

struct CourseAlgorithm {
    Stage stage;
    const char* name;
};

constexpr std::array<CourseAlgorithm, 7> searchAlgorithms{{
    {Stage::sequentialSearch, "顺序查找"},
    {Stage::binarySearch, "折半查找"},
    {Stage::bstSearch, "二叉排序树查找"},
    {Stage::btreeSearch, "B 树查找"},
    {Stage::trieSearch, "字典树前缀查找"},
    {Stage::openAddressing, "开放地址法散列查找"},
    {Stage::chaining, "链地址法散列查找"},
}};

constexpr std::array<CourseAlgorithm, 4> tradingAlgorithms{{
    {Stage::insertionSort, "直接插入排序"},
    {Stage::quickSort, "快速排序"},
    {Stage::heapSort, "堆排序"},
    {Stage::mergeSort, "归并排序"},
}};

constexpr std::string_view printedDatePrefix = "日期: ";
constexpr std::string_view printedAslPrefix = "ASL为：";

ApiError unavailable(std::string message) {
    return {503, "DATA_UNAVAILABLE", std::move(message)};
}

bool readLine(std::istream& stream, std::string& line) {
    if (!std::getline(stream, line)) {
        if (stream.bad()) {
            throw std::runtime_error("读取文本数据失败");
        }
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return true;
}

std::ifstream openFile(const fs::path& path) {
    if (!fs::is_regular_file(path)) {
        throw std::runtime_error("文件缺失");
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("文件无法读取");
    }
    return input;
}

void requireFileSize(const fs::path& path) {
    if (fs::file_size(path) > artifactLimit) {
        throw std::runtime_error("数据文件过大");
    }
}

Stocks readStocks(const fs::path& path) {
    auto input = openFile(path);
    requireFileSize(path);
    Stocks records;
    std::set<std::string> codes;
    Stock fields{};
    std::array<bool, fieldNames.size()> present{};
    bool hasFields = false;
    auto append = [&] {
        if (hasFields) {
            if (!validStockCode(fields[codeField]) || !validText(fields[shortNameField]) ||
                !codes.insert(fields[codeField]).second || records.size() >= 5000) {
                throw std::runtime_error("股票代码、简称或记录数无效");
            }
            records.push_back(std::move(fields));
            fields = Stock{};
            present.fill(false);
            hasFields = false;
        }
    };

    std::string line;
    while (readLine(input, line)) {
        if (line.empty()) {
            continue;
        }
        if (line == "#") {
            append();
            continue;
        }
        const std::string_view row(line);
        const auto colon = row.find(':');
        const auto name = row.substr(0, colon);
        const auto field = std::find_if(fieldNames.begin(), fieldNames.end(),
                                         [&](const FieldNames& labels) { return labels.file == name; });
        if (colon == std::string_view::npos || field == fieldNames.end()) {
            throw std::runtime_error("股票字段格式无效");
        }
        const auto index = static_cast<std::size_t>(field - fieldNames.begin());
        if (present[index]) {
            throw std::runtime_error("股票字段重复");
        }
        fields[index] = row.substr(colon + 1);
        // Validate UTF-8 before taking a new snapshot or replacing an existing one.
        (void) Json(fields[index]).dump();
        present[index] = true;
        hasFields = true;
    }
    append();
    return records;
}

Json toJson(const Stock& stock, std::size_t position) {
    Json result{{"position", position}};
    for (std::size_t index = 0; index < fieldNames.size(); ++index) {
        result[fieldNames[index].json] = stock[index];
    }
    return result;
}

std::string_view printedStockValue(std::string_view line, FieldNames field) {
    if (line.substr(0, field.print.size()) != field.print || line.substr(field.print.size(), 2) != ": ") {
        throw std::runtime_error("算法输出的股票基本信息格式无效");
    }
    return line.substr(field.print.size() + 2);
}

Stock readPrintedStock(std::istream& input, std::string line) {
    Stock printed{};
    for (std::size_t index = 0; index < fieldNames.size(); ++index) {
        if (index != 0 && !readLine(input, line)) {
            throw std::runtime_error("算法输出未包含完整的股票基本信息");
        }
        printed[index] = printedStockValue(line, fieldNames[index]);
    }
    return printed;
}

std::size_t locate(const Stocks& stocks, const std::string& code) {
    const auto found = std::find_if(stocks.begin(), stocks.end(),
                                    [&](const Stock& stock) { return stock[codeField] == code; });
    if (found == stocks.end()) {
        throw ApiError(404, "STOCK_NOT_FOUND", "未找到该股票");
    }
    return static_cast<std::size_t>(found - stocks.begin());
}

double parseNumber(std::string_view value) {
    std::size_t end = 0;
    const double number = std::stod(std::string(value), &end);
    if (value.find_first_not_of(" \t", end) != std::string_view::npos || !std::isfinite(number)) {
        throw std::runtime_error("行情数值格式无效");
    }
    return number;
}

std::string isoDate(std::string_view compact) {
    if (compact.size() != 8) {
        throw std::runtime_error("行情日期格式无效");
    }
    const auto date = std::string(compact.substr(0, 4)) + '-' + std::string(compact.substr(4, 2)) +
                      '-' + std::string(compact.substr(6));
    if (!validDate(date)) {
        throw std::runtime_error("行情日期格式无效");
    }
    return date;
}

using HistoryFields = std::array<std::string_view, 10>;

Json historyPoint(const HistoryFields& fields, const std::string& date) {
    return {{"date", date}, {"open", parseNumber(fields[1])}, {"close", parseNumber(fields[2])},
            {"high", parseNumber(fields[3])}, {"low", parseNumber(fields[4])},
            {"volume", parseNumber(fields[5])}, {"turnover", parseNumber(fields[6])},
            {"turnoverRate", fields[7]}, {"changePercent", fields[8]},
            {"change", parseNumber(fields[9])}};
}

HistoryFields detailFields(std::string_view line) {
    HistoryFields result{};
    std::size_t cursor = 0;
    for (std::size_t index = 0; index < result.size(); ++index) {
        const auto separator = line.find(';', cursor);
        if ((separator == std::string_view::npos) != (index == result.size() - 1)) {
            throw std::runtime_error("行情字段数量无效");
        }
        result[index] = line.substr(cursor, separator == std::string_view::npos ? separator : separator - cursor);
        cursor = separator == std::string_view::npos ? line.size() : separator + 1;
    }
    return result;
}

HistoryFields printedFields(std::string_view line) {
    constexpr std::array<std::string_view, 10> labels{{
        printedDatePrefix, " 开盘价: ", " 收盘价: ", " 最高价: ", " 最低价: ", " 成交量: ",
        " 成交额: ", " 换手率: ", " 涨跌幅: ", " 涨跌额: ",
    }};
    if (line.substr(0, labels[0].size()) != labels[0]) {
        throw std::runtime_error("算法行情记录格式无效");
    }
    HistoryFields result{};
    std::size_t cursor = labels[0].size();
    for (std::size_t index = 1; index < labels.size(); ++index) {
        const auto next = line.find(labels[index], cursor);
        if (next == std::string_view::npos) {
            throw std::runtime_error("算法行情记录格式无效");
        }
        result[index - 1] = line.substr(cursor, next - cursor);
        cursor = next + labels[index].size();
    }
    result.back() = line.substr(cursor);
    return result;
}

Json historyPage(const std::string& code, Json items, Pagination page, std::size_t total) {
    return {{"code", code}, {"items", std::move(items)}, {"page", page.page},
            {"pageSize", page.pageSize}, {"total", total}};
}

class RunDirectory {
public:
    explicit RunDirectory(const fs::path& work) {
        std::string name = (work / "run.XXXXXX").string();
        if (mkdtemp(name.data()) == nullptr) {
            throw std::runtime_error("无法创建独立运行目录");
        }
        path = name;
    }
    RunDirectory(const RunDirectory&) = delete;
    RunDirectory& operator=(const RunDirectory&) = delete;
    ~RunDirectory() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    fs::path path;
};

class WorkLock {
public:
    explicit WorkLock(const fs::path& path) {
        descriptor_ = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (descriptor_ < 0) {
            throw std::runtime_error("无法打开 GUI 工作数据锁");
        }
        if (flock(descriptor_, LOCK_EX | LOCK_NB) != 0) {
            close(descriptor_);
            throw std::runtime_error("此 GUI 工作目录正在被另一服务使用");
        }
    }
    WorkLock(const WorkLock&) = delete;
    WorkLock& operator=(const WorkLock&) = delete;
    ~WorkLock() { close(descriptor_); }

private:
    int descriptor_;
};

void syncFile(const fs::path& path) {
#if defined(__MSYS__)
    // Windows FlushFileBuffers requires a handle opened for writing.
    constexpr int access = O_WRONLY;
#else
    constexpr int access = O_RDONLY;
#endif
    const int fd = open(path.c_str(), access | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) {
        throw std::runtime_error("无法打开待提交的工作数据");
    }
    const int result = fsync(fd);
    close(fd);
    if (result != 0) {
        throw std::runtime_error("无法同步待提交的工作数据");
    }
}

bool contains(const fs::path& root, const fs::path& path) {
    return std::mismatch(root.begin(), root.end(), path.begin(), path.end()).first == root.end();
}

fs::path initWork(const fs::path& data, const fs::path& candidate) {
    const auto work = fs::weakly_canonical(candidate);
    if (contains(data, work) || contains(work, data) ||
        (fs::exists(work) && fs::exists(data) && fs::equivalent(work, data))) {
        throw std::runtime_error("GUI 工作目录必须与原始数据目录独立");
    }
    fs::create_directories(work);
    return work;
}

std::string fileStatus(const fs::path& path) {
    std::error_code error;
    const bool regular = fs::is_regular_file(path, error);
    if (regular) {
        std::ifstream input(path, std::ios::binary);
        return input ? "ready" : "invalid";
    }
    if (!error || error == std::errc::no_such_file_or_directory) {
        return fs::exists(path, error) ? "invalid" : "missing";
    }
    return "invalid";
}

Json fileInfo(const char* id, const char* label, const fs::path& path, const std::string& status,
              Json count = nullptr) {
    return {{"id", id}, {"label", label}, {"path", path.string()}, {"status", status}, {"count", std::move(count)}};
}

struct HistoryInventory {
    std::string status;
    Json count;
};

HistoryInventory historyInventory(const fs::path& dir, const std::optional<Stocks>& source) {
    try {
        if (!fs::is_directory(dir)) {
            return {fs::exists(dir) ? "invalid" : "missing", nullptr};
        }
        std::vector<fs::path> files;
        if (source) {
            for (const auto& stock : *source) {
                files.push_back(dir / (stock[codeField] + ".txt"));
            }
        } else {
            for (const auto& entry : fs::directory_iterator(dir)) {
                if (entry.path().extension() == ".txt") {
                    files.push_back(entry.path());
                }
            }
        }
        std::size_t count = 0;
        std::string line;
        for (const auto& file : files) {
            if (!fs::exists(file)) {
                return {"missing", nullptr};
            }
            auto input = openFile(file);
            requireFileSize(file);
            while (readLine(input, line)) {
                if (!line.empty()) {
                    ++count;
                }
            }
        }
        return {"ready", count};
    } catch (const std::exception&) {
        return {"invalid", nullptr};
    }
}

bool digits(std::string_view value) {
    return std::all_of(value.begin(), value.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
}

struct SearchOutput {
    Json items = Json::array();
    std::size_t total = 0;
    std::string aslText;
};

SearchOutput readSearchOutput(const fs::path& path, const Stocks& stocks, const std::string& query,
                              bool prefixSearch, Pagination pagination) {
    auto input = openFile(path);
    requireFileSize(path);
    std::string line;
    if (!readLine(input, line)) {
        throw std::runtime_error("缺少课程查找结果");
    }
    SearchOutput output;
    if (line != "查找失败") {
        std::set<std::string> returnedCodes;
        do {
            const auto printed = readPrintedStock(input, line);
            const auto index = locate(stocks, printed[codeField]);
            const auto& name = printed[englishNameField];
            const bool matches = prefixSearch ? name.compare(0, query.size(), query) == 0 : name == query;
            if (printed != stocks[index] || !matches || !returnedCodes.insert(printed[codeField]).second) {
                throw std::runtime_error("课程查找结果与工作档案不一致");
            }

            std::size_t historyCount = 0;
            while (readLine(input, line) && line.compare(0, printedDatePrefix.size(), printedDatePrefix) == 0) {
                (void) printedFields(line);
                ++historyCount;
            }
            if (output.total >= pagination.offset() && output.items.size() < pagination.pageSize) {
                auto stock = toJson(printed, index + 1);
                stock["historyCount"] = historyCount;
                output.items.push_back(std::move(stock));
            }
            ++output.total;
        } while (prefixSearch && input && line.compare(0, printedAslPrefix.size(), printedAslPrefix) != 0);

        if (line.compare(0, printedAslPrefix.size(), printedAslPrefix) != 0) {
            throw std::runtime_error("缺少课程查找 ASL");
        }
        const auto value = std::string_view(line).substr(printedAslPrefix.size());
        const auto decimal = value.find('.');
        if (decimal == std::string_view::npos || decimal == 0 || value.size() - decimal != 3 ||
            !digits(value.substr(0, decimal)) || !digits(value.substr(decimal + 1))) {
            throw std::runtime_error("课程查找 ASL 格式无效");
        }
        output.aslText = value;
    }
    if (readLine(input, line)) {
        throw std::runtime_error("课程查找结果包含多余内容");
    }
    return output;
}

constexpr std::string_view kcnLabel = "总的关键字比较次数KCN为：";
constexpr std::string_view rmnLabel = "总的记录移动次数RMN为：";

struct TradingOutput {
    Json items = Json::array();
    std::size_t total = 0;
    std::size_t kcn = 0;
    std::size_t rmn = 0;
};

std::size_t tradingCount(std::string_view line, std::string_view label) {
    if (line.substr(0, label.size()) != label) {
        throw std::runtime_error("课程统计计数标签缺失");
    }
    line.remove_prefix(label.size());
    std::size_t count = 0;
    const auto end = line.data() + line.size();
    const auto parsed = std::from_chars(line.data(), end, count);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::runtime_error("课程统计计数格式无效");
    }
    return count;
}

struct TradingVolume {
    std::string date;
    std::string text;
    double amount;
};

TradingVolume tradingVolume(std::string_view line, Stage stage) {
    const bool daily = stage == Stage::mergeSort;
    if (!daily) {
        if (line.substr(0, printedDatePrefix.size()) != printedDatePrefix) {
            throw std::runtime_error("课程统计日期缺失");
        }
        line.remove_prefix(printedDatePrefix.size());
    }
    const std::string_view separator = daily ? " " : " 成交量: ";
    constexpr std::size_t dateLength = 8;
    if (line.size() < dateLength + separator.size() || line.substr(dateLength, separator.size()) != separator) {
        throw std::runtime_error("课程统计成交量格式无效");
    }
    const auto text = line.substr(dateLength + separator.size());
    const auto unsignedText = text.substr(!text.empty() && text.front() == '-' ? 1 : 0);
    const auto decimal = unsignedText.find('.');
    const bool valid = stage == Stage::heapSort
        ? !unsignedText.empty() && digits(unsignedText)
        : decimal != std::string_view::npos && decimal > 0 && unsignedText.size() - decimal == 4 &&
          digits(unsignedText.substr(0, decimal)) && digits(unsignedText.substr(decimal + 1));
    if (!valid) {
        throw std::runtime_error("课程统计成交量精度无效");
    }
    return {isoDate(line.substr(0, dateLength)), std::string(text), parseNumber(text)};
}

std::size_t tradingStock(std::istream& input, std::string line, const Stocks& stocks, bool topThree) {
    // HeapSort prints only the six fields shown in the course template.
    if (topThree) {
        const auto code = printedStockValue(line, fieldNames[codeField]);
        const auto index = locate(stocks, std::string(code));
        for (const auto field : {shortNameField, industryCodeField, industryField, subIndustryField, companyNameField}) {
            if (!readLine(input, line) || printedStockValue(line, fieldNames[field]) != stocks[index][field]) {
                throw std::runtime_error("课程堆排序结果与工作档案不一致");
            }
        }
        return index;
    }
    const auto printed = readPrintedStock(input, std::move(line));
    const auto index = locate(stocks, printed[codeField]);
    if (printed != stocks[index]) {
        throw std::runtime_error("课程排序结果与工作档案不一致");
    }
    return index;
}

TradingOutput readTradingOutput(const fs::path& path, const Stocks& stocks, Stage stage,
                                const TradingFilter& filter, Pagination pagination) {
    auto input = openFile(path);
    requireFileSize(path);
    std::string line;
    if (!readLine(input, line)) {
        throw std::runtime_error("课程统计输出为空");
    }
    const bool topThree = stage == Stage::heapSort;
    TradingOutput output;
    std::optional<double> previousVolume;
    const auto append = [&](const TradingVolume& volume, std::optional<std::size_t> index) {
        if (previousVolume && (topThree ? volume.amount > *previousVolume : volume.amount < *previousVolume)) {
            throw std::runtime_error("课程统计输出顺序无效");
        }
        previousVolume = volume.amount;
        const auto rank = ++output.total;
        if (rank > pagination.offset() && output.items.size() < pagination.pageSize) {
            Json row{{"rank", rank}, {"date", volume.date}, {"volume", volume.amount}, {"volumeText", volume.text}};
            if (index) {
                row["stock"] = toJson(stocks[*index], *index + 1);
            }
            output.items.push_back(std::move(row));
        }
    };
    if (stage != Stage::mergeSort) {
        std::set<std::size_t> seen;
        while (line.compare(0, kcnLabel.size(), kcnLabel) != 0) {
            const auto index = tradingStock(input, line, stocks, topThree);
            if (!seen.insert(index).second || (topThree && seen.size() > 3) ||
                (!filter.city.empty() && stocks[index][cityField] != filter.city) ||
                (!filter.industryCode.empty() && stocks[index][industryCodeField] != filter.industryCode) ||
                !readLine(input, line)) {
                throw std::runtime_error("课程股票统计记录与查询条件不一致");
            }
            const auto volume = tradingVolume(line, stage);
            if (volume.date != filter.date || !readLine(input, line) || line != "----------------------------" ||
                !readLine(input, line)) {
                throw std::runtime_error("课程股票统计结果结构无效");
            }
            append(volume, index);
        }
    }
    output.kcn = tradingCount(line, kcnLabel);
    if (!readLine(input, line)) {
        throw std::runtime_error("课程统计缺少 RMN");
    }
    output.rmn = tradingCount(line, rmnLabel);
    if (stage == Stage::mergeSort) {
        std::set<std::string> dates;
        while (readLine(input, line)) {
            const auto volume = tradingVolume(line, stage);
            if (!dates.insert(volume.date).second) {
                throw std::runtime_error("课程统计日期重复");
            }
            append(volume, std::nullopt);
        }
    } else if (readLine(input, line)) {
        throw std::runtime_error("课程股票统计结果包含多余内容");
    }
    if (output.total == 0 && (output.kcn != 0 || output.rmn != 0)) {
        throw std::runtime_error("空结果的课程统计计数无效");
    }
    return output;
}

std::string tradingInput(Stage stage, const TradingFilter& filter) {
    if (stage == Stage::mergeSort) {
        return filter.industryCode + '\n';
    }
    const auto date = filter.date.substr(0, 4) + filter.date.substr(5, 2) + filter.date.substr(8, 2);
    if (stage == Stage::quickSort) {
        return date + ' ' + filter.city + '\n';
    }
    if (stage == Stage::heapSort) {
        return filter.industryCode + ' ' + date + '\n';
    }
    return date + '\n';
}

std::string lowerAscii(std::string text) {
    for (auto& ch : text) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return text;
}

}  // namespace

bool validDate(const std::string& value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-' ||
        !digits(std::string_view(value).substr(0, 4)) || !digits(std::string_view(value).substr(5, 2)) ||
        !digits(std::string_view(value).substr(8))) {
        return false;
    }
    const int year = std::stoi(value.substr(0, 4));
    const int month = std::stoi(value.substr(5, 2));
    const int day = std::stoi(value.substr(8));
    if (year == 0 || month < 1 || month > 12) {
        return false;
    }
    constexpr std::array<int, 12> days{{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return day >= 1 && day <= days[static_cast<std::size_t>(month - 1)] + (month == 2 && leap ? 1 : 0);
}

bool validText(const std::string& value, bool allowTab) {
    return std::none_of(value.begin(), value.end(), [allowTab](unsigned char ch) {
        return (ch < 32 || ch == 127) && !(allowTab && ch == '\t');
    });
}

bool validTradingToken(const std::string& value) {
    return !value.empty() && value.size() <= 512 && value.find(' ') == std::string::npos && validText(value);
}

bool validStockCode(const std::string& value) {
    return !value.empty() && value.size() <= 64 && std::all_of(value.begin(), value.end(), [](unsigned char ch) {
        return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
               ch == '_' || ch == '-';
    });
}

struct StockStore::Impl {
    Impl(fs::path data, fs::path work, AlgorithmExecutor processExecutor, QaSettings qaSettings)
        : dataDir(fs::weakly_canonical(data)), workDir(initWork(dataDir, work)), workLock(workDir / ".lock"),
          original(dataDir / "stocks.txt"), working(workDir / "stocks.txt"), detail(dataDir / "detail"),
          executor(std::move(processExecutor)), qa(std::move(qaSettings)) {
        try {
            if (fs::exists(working)) {
                stocks = readStocks(working);
            } else if (fs::is_regular_file(original)) {
                installOriginal();
            }
        } catch (const std::exception&) {
            // Keep diagnostics and the reset operation available when the dataset is incomplete.
        }
    }

    const Stocks& loaded() const {
        std::error_code error;
        if (!stocks || !fs::is_regular_file(working, error)) {
            throw unavailable("股票工作数据缺失或无法读取，请检查课程数据并恢复原始数据");
        }
        return *stocks;
    }

    bool qaDataReady() const {
        return fileStatus(dataDir / "entity.txt") == "ready" && fileStatus(dataDir / "relation.txt") == "ready";
    }

    void installOriginal() {
        RunDirectory run(workDir);
        const auto candidate = run.path / "stocks.txt";
        requireFileSize(original);
        fs::copy_file(original, candidate);
#if defined(__MSYS__)
        fs::permissions(candidate, fs::perms::owner_write, fs::perm_options::add);
#endif
        auto checked = readStocks(candidate);
        install(candidate, std::move(checked));
    }

    void install(const fs::path& candidate, Stocks checked) {
        syncFile(candidate);
        fs::rename(candidate, working);
        stocks = std::move(checked);
        const int dir = open(workDir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (dir >= 0) {
            (void) fsync(dir);
            close(dir);
        }
    }

    Json execute(Stage stage, const fs::path& where, const std::string& input) const {
        if (!fs::is_directory(detail)) {
            throw unavailable("逐股行情目录 detail 缺失或无法读取");
        }
        if (!fs::is_regular_file(working)) {
            throw unavailable("股票工作数据文件缺失");
        }
        fs::copy_file(working, where / "stocks.txt");
        fs::create_directory_symlink(detail, where / "detail");
        std::ofstream file(where / "input.txt", std::ios::binary);
        file << input;
        file.close();
        if (!file) {
            throw std::runtime_error("无法写入算法输入");
        }

        return checkedExecutionMetrics(stage, executor.run(stage, where));
    }

    Json readPrinted(const fs::path& path, const Stock& expected, std::size_t position, Pagination pagination) const {
        auto input = openFile(path);
        requireFileSize(path);
        std::string line;
        if (!readLine(input, line)) {
            throw std::runtime_error("缺少课程股票信息结果");
        }
        const auto printed = readPrintedStock(input, line);
        if (printed != expected) {
            throw std::runtime_error("课程算法返回的股票信息与预期记录不一致");
        }

        std::size_t total = 0;
        auto items = Json::array();
        while (readLine(input, line)) {
            const auto fields = printedFields(line);
            if (total >= pagination.offset() && items.size() < pagination.pageSize) {
                auto point = historyPoint(fields, isoDate(fields[0]));
                (void) point.dump();
                items.push_back(std::move(point));
            }
            ++total;
        }
        auto stock = toJson(printed, position);
        stock["historyCount"] = total;
        stock["history"] = historyPage(printed[codeField], std::move(items), pagination, total);
        return stock;
    }

    Response mutate(Stage stage, const std::string& code, const std::optional<std::string>& companyName) {
        std::unique_lock<std::shared_mutex> lock(mutex);
        const auto& current = loaded();
        const auto index = locate(current, code);
        const auto& name = current[index][shortNameField];
        if (name.empty() || std::count_if(current.begin(), current.end(), [&](const Stock& stock) {
                return stock[shortNameField] == name;
            }) != 1) {
            throw ApiError(409, "AMBIGUOUS_SHORT_NAME", "现有简称无法唯一定位该股票");
        }

        auto expected = current;
        Stock result = current[index];
        std::string text = name + '\n';
        if (companyName) {
            result[companyNameField] = *companyName;
            expected[index] = result;
            text += *companyName + '\n';
        } else {
            expected.erase(expected.begin() + static_cast<Stocks::difference_type>(index));
        }

        RunDirectory run(workDir);
        const auto metrics = execute(stage, run.path, text);
        const auto candidate = run.path / "new_stocks.txt";
        Stocks output;
        try {
            (void) readPrinted(run.path / "result.txt", result, index + 1, {1, 0});
            output = readStocks(candidate);
            if (output != expected) {
                throw std::runtime_error("算法结果改变了预期以外的基本信息");
            }
        } catch (const std::exception&) {
            throw ApiError(502, "ALGORITHM_FAILED", "课程算法输出未通过校验，工作数据未更新", metrics);
        }
        auto response = success(toJson(result, index + 1), metrics);
        try {
            install(candidate, std::move(output));
        } catch (const std::exception&) {
            throw ApiError(500, "WRITE_FAILED", "无法更新 GUI 工作数据", metrics);
        }
        return response;
    }

    fs::path dataDir;
    fs::path workDir;
    WorkLock workLock;
    fs::path original;
    fs::path working;
    fs::path detail;
    AlgorithmExecutor executor;
    QaSettings qa;
    mutable std::shared_mutex mutex;
    mutable std::mutex parallelCpu;
    mutable std::mutex qaWorker;
    std::optional<Stocks> stocks;
};

StockStore::StockStore(fs::path data, fs::path work, AlgorithmExecutor executor, QaSettings qa)
    : impl_(std::make_unique<Impl>(std::move(data), std::move(work), std::move(executor), std::move(qa))) {}

StockStore::~StockStore() = default;

Json StockStore::modules() const {
    const auto entry = [&](Stage stage, const char* name) {
        return Json{{"stage", static_cast<int>(stage)}, {"name", name},
                    {"status", impl_->executor.available(stage) ? "connected" : "unavailable"}};
    };
    auto items = Json::array({entry(Stage::storage, "按顺序表位置查询"), entry(Stage::deletion, "删除股票"),
                              entry(Stage::modification, "修改公司全称")});
    for (const auto& algorithm : searchAlgorithms) {
        items.push_back(entry(algorithm.stage, algorithm.name));
    }
    for (const auto& algorithm : tradingAlgorithms) {
        items.push_back(entry(algorithm.stage, algorithm.name));
    }
    items.push_back(entry(Stage::sequentialReduction, "顺序表并行评估"));
    items.push_back(entry(Stage::treePrefix, "二叉树并行评估"));
    items.push_back(entry(Stage::entityRecognition, "股票实体识别"));
    items.push_back(entry(Stage::relationExtraction, "股票关系抽取"));
    items.push_back(entry(Stage::graphConstruction, "股票图谱查询"));
    items.push_back(entry(Stage::stockRecommendation, "股票推荐"));
    items.push_back(entry(Stage::stockQa, "AI 智能问答"));
    return {{"items", std::move(items)}};
}

Json StockStore::info() const {
    std::shared_lock<std::shared_mutex> lock(impl_->mutex);
    const auto& data = impl_->dataDir;
    auto originalStatus = fileStatus(impl_->original);
    auto workingStatus = fileStatus(impl_->working);
    std::optional<Stocks> original;
    if (originalStatus == "ready") {
        try {
            original = readStocks(impl_->original);
        } catch (const std::exception&) {
            originalStatus = "invalid";
        }
    }
    if (workingStatus == "ready" && !impl_->stocks) {
        workingStatus = "invalid";
    }
    const auto history = historyInventory(impl_->detail, original);
    const Json stockCount = workingStatus == "ready" ? Json(impl_->stocks->size()) : Json(nullptr);
    const auto availableModules = modules().at("items");
    const auto moduleCount = std::count_if(availableModules.begin(), availableModules.end(), [](const Json& module) {
        return module.at("status") == "connected";
    });
    utsname system{};
    const bool known = uname(&system) == 0;
    return {{"name", "股票信息管理与智能分析系统"}, {"englishName", "Stock Analytics"}, {"status", "ok"},
            {"environment", {{"platform", known ? system.sysname : "POSIX"},
                             {"platformRelease", known ? system.release : "unknown"},
                             {"architecture", known ? system.machine : "unknown"}, {"compiler", GUI_COMPILER},
                             {"cppStandard", "C++17"}, {"buildType", GUI_BUILD_TYPE}, {"mongoose", "7.23"},
                             {"nlohmannJson", "3.12.0"}}},
            {"summary", {{"stockCount", stockCount}, {"historyCount", history.count},
                         {"webModuleCount", moduleCount}, {"completedStageCount", 21}}},
            {"dataFiles", Json::array({
                fileInfo("stocks", "课程股票基本信息", impl_->original, originalStatus,
                         original ? Json(original->size()) : Json(nullptr)),
                fileInfo("workingStocks", "股票工作副本", impl_->working, workingStatus, stockCount),
                fileInfo("detail", "课程逐股日行情", impl_->detail, history.status, history.count),
                fileInfo("entity", "课程知识图谱实体", data / "entity.txt", fileStatus(data / "entity.txt")),
                fileInfo("relation", "课程知识图谱关系", data / "relation.txt", fileStatus(data / "relation.txt")),
                fileInfo("trades", "课程逐笔交易", data / "trades.txt", fileStatus(data / "trades.txt")),
            })},
            {"architecture", Json::array({"C++17", "Mongoose", "nlohmann/json", "libcurl", "DeepSeek", "React",
                                         "TypeScript", "Vite", "Tailwind CSS", "ECharts", "Lucide React", "CMake", "TXT", "REST"})}};
}

Json StockStore::list(const StockFilter& filter, Pagination pagination) const {
    std::shared_lock<std::shared_mutex> lock(impl_->mutex);
    const auto& stocks = impl_->loaded();
    std::array<std::set<std::string>, 3> options;
    std::size_t total = 0;
    auto rows = Json::array();
    const auto search = lowerAscii(filter.query);
    for (std::size_t index = 0; index < stocks.size(); ++index) {
        const auto& stock = stocks[index];
        options[0].insert(stock[cityField]);
        options[1].insert(stock[industryField]);
        options[2].insert(stock[exchangeField]);
        if ((!filter.city.empty() && stock[cityField] != filter.city) ||
            (!filter.industry.empty() && stock[industryField] != filter.industry) ||
            (!filter.exchange.empty() && stock[exchangeField] != filter.exchange)) {
            continue;
        }
        if (!search.empty() && lowerAscii(stock[codeField]).find(search) == std::string::npos &&
            lowerAscii(stock[shortNameField]).find(search) == std::string::npos &&
            lowerAscii(stock[englishNameField]).find(search) == std::string::npos &&
            lowerAscii(stock[companyNameField]).find(search) == std::string::npos) {
            continue;
        }
        if (total >= pagination.offset() && rows.size() < pagination.pageSize) {
            rows.push_back(toJson(stock, index + 1));
        }
        ++total;
    }
    for (auto& values : options) {
        values.erase("");
    }
    return {{"items", std::move(rows)}, {"page", pagination.page}, {"pageSize", pagination.pageSize}, {"total", total},
            {"filters", {{"cities", options[0]}, {"industries", options[1]}, {"exchanges", options[2]}}}};
}

Json StockStore::get(const std::string& code) const {
    std::shared_lock<std::shared_mutex> lock(impl_->mutex);
    const auto& stocks = impl_->loaded();
    const auto index = locate(stocks, code);
    return toJson(stocks[index], index + 1);
}

Json StockStore::history(const std::string& code, const HistoryRange& range, Pagination pagination) const {
    {
        std::shared_lock<std::shared_mutex> lock(impl_->mutex);
        (void) locate(impl_->loaded(), code);
    }
    const auto path = impl_->detail / (code + ".txt");
    Json items = Json::array();
    std::size_t total = 0;
    try {
        auto input = openFile(path);
        requireFileSize(path);
        std::string line;
        while (readLine(input, line)) {
            if (line.empty()) {
                continue;
            }
            const auto fields = detailFields(line);
            const auto date = isoDate(fields[0]);
            if ((!range.from.empty() && date < range.from) || (!range.to.empty() && date > range.to)) {
                continue;
            }
            if (total >= pagination.offset() && items.size() < pagination.pageSize) {
                auto point = historyPoint(fields, date);
                (void) point.dump();
                items.push_back(std::move(point));
            }
            ++total;
        }
    } catch (const std::exception&) {
        throw unavailable("该股票的日行情文件缺失、无法读取或格式无效");
    }
    return historyPage(code, std::move(items), pagination, total);
}

Response StockStore::position(std::size_t pos, Pagination pagination) const {
    if (pos == 0) {
        throw ApiError(400, "INVALID_PARAMETER", "股票位置从 1 开始");
    }
    std::shared_lock<std::shared_mutex> lock(impl_->mutex);
    const auto& stocks = impl_->loaded();
    if (pos > stocks.size()) {
        throw ApiError(404, "STOCK_NOT_FOUND", "该顺序表位置没有股票");
    }
    RunDirectory run(impl_->workDir);
    const auto metrics = impl_->execute(Stage::storage, run.path, std::to_string(pos) + '\n');
    try {
        return success(impl_->readPrinted(run.path / "result.txt", stocks[pos - 1], pos, pagination), metrics);
    } catch (const std::exception&) {
        throw ApiError(502, "ALGORITHM_FAILED", "课程算法输出未通过校验", metrics);
    }
}

Response StockStore::search(Stage stage, const std::string& query, Pagination pagination) const {
    const auto algorithm = std::find_if(searchAlgorithms.begin(), searchAlgorithms.end(),
                                        [stage](const CourseAlgorithm& candidate) { return candidate.stage == stage; });
    if (algorithm == searchAlgorithms.end()) {
        throw ApiError(400, "INVALID_PARAMETER", "请选择第 4–10 关的查找算法");
    }
    const bool prefixSearch = stage == Stage::trieSearch;
    std::shared_lock<std::shared_mutex> lock(impl_->mutex);
    const auto& stocks = impl_->loaded();
    RunDirectory run(impl_->workDir);
    const auto metrics = impl_->execute(stage, run.path, query + '\n');
    try {
        auto output = readSearchOutput(run.path / "result.txt", stocks, query, prefixSearch, pagination);
        const bool matched = output.total != 0;
        return success({{"stage", static_cast<int>(stage)}, {"name", algorithm->name},
                        {"mode", prefixSearch ? "prefix" : "exact"}, {"query", query},
                        {"matched", matched}, {"asl", matched ? Json(parseNumber(output.aslText)) : Json(nullptr)},
                        {"aslText", matched ? Json(output.aslText) : Json(nullptr)}, {"items", std::move(output.items)},
                        {"total", output.total}, {"page", pagination.page}, {"pageSize", pagination.pageSize}}, metrics);
    } catch (const std::exception&) {
        throw ApiError(502, "ALGORITHM_FAILED", "课程查找输出未通过校验", metrics);
    }
}

Json StockStore::tradingOptions() const {
    std::shared_lock<std::shared_mutex> lock(impl_->mutex);
    const auto& stocks = impl_->loaded();
    std::set<std::string> cities;
    std::set<std::string> industries;
    for (const auto& stock : stocks) {
        if (validTradingToken(stock[cityField])) {
            cities.insert(stock[cityField]);
        }
        if (validTradingToken(stock[industryCodeField])) {
            industries.insert(stock[industryCodeField]);
        }
    }
    return {{"cities", cities}, {"industryCodes", industries}};
}

Response StockStore::trading(Stage stage, const TradingFilter& filter, Pagination pagination) const {
    const auto algorithm = std::find_if(tradingAlgorithms.begin(), tradingAlgorithms.end(),
                                        [stage](const CourseAlgorithm& candidate) { return candidate.stage == stage; });
    if (algorithm == tradingAlgorithms.end()) {
        throw ApiError(400, "INVALID_PARAMETER", "请选择第 11～14 关的交易统计算法");
    }
    std::shared_lock<std::shared_mutex> lock(impl_->mutex);
    const auto& stocks = impl_->loaded();
    RunDirectory run(impl_->workDir);
    const auto metrics = impl_->execute(stage, run.path, tradingInput(stage, filter));
    try {
        auto output = readTradingOutput(run.path / "result.txt", stocks, stage, filter, pagination);
        auto query = Json::object();
        if (!filter.date.empty()) query["date"] = filter.date;
        if (!filter.city.empty()) query["city"] = filter.city;
        if (!filter.industryCode.empty()) query["industryCode"] = filter.industryCode;
        return success({{"stage", static_cast<int>(stage)}, {"name", algorithm->name}, {"query", std::move(query)},
                        {"mode", stage == Stage::mergeSort ? "daily" : "stock"},
                        {"order", stage == Stage::heapSort ? "descending" : "ascending"},
                        {"kcn", output.kcn}, {"rmn", output.rmn}, {"items", std::move(output.items)},
                        {"total", output.total}, {"page", pagination.page}, {"pageSize", pagination.pageSize}}, metrics);
    } catch (const std::exception&) {
        throw ApiError(502, "ALGORITHM_FAILED", "课程交易统计输出未通过校验", metrics);
    }
}

Response StockStore::parallel(Stage stage, int tradeId) const {
    const auto trades = impl_->dataDir / "trades.txt";
    if (fileStatus(trades) != "ready") {
        throw unavailable("课程逐笔成交文件 trades.txt 缺失或无法读取");
    }
    // Each native run loads the full trade file and keeps its own working arrays.
    std::unique_lock<std::mutex> lock(impl_->parallelCpu, std::try_to_lock);
    if (!lock.owns_lock()) {
        throw ApiError(503, "SERVER_BUSY", "本机 CPU 正在运行另一项并行计算实验，请稍后重试");
    }
    const RunDirectory run(impl_->workDir);
    return runParallelAnalysis(impl_->executor, stage, tradeId, trades, run.path);
}

Response StockStore::graphText(Stage stage, const std::vector<std::string>& lines) const {
    const RunDirectory run(impl_->workDir);
    return runGraphText(impl_->executor, stage, run.path, lines);
}

Json StockStore::graphEntities(const std::string& query, Pagination pagination) const {
    return listGraphEntities(impl_->dataDir, query, pagination);
}

Response StockStore::graphNeighbors(const GraphSelection& selection, Pagination pagination) const {
    const RunDirectory run(impl_->workDir);
    return queryGraph(impl_->executor, impl_->dataDir, run.path, selection, pagination);
}

Response StockStore::graphRecommendations(const std::string& entity, Pagination pagination) const {
    const RunDirectory run(impl_->workDir);
    return recommendGraphStocks(impl_->executor, impl_->dataDir, run.path, entity, pagination);
}

Json StockStore::qaStatus() const {
    return {{"configuration", qaConfigStatusName(impl_->qa.status)}, {"graphReady", impl_->qaDataReady()},
            {"algorithmReady", impl_->executor.available(Stage::stockQa)}};
}

Response StockStore::ask(const std::string& question) const {
    if (!impl_->executor.available(Stage::stockQa)) {
        throw ApiError(503, "QA_PROGRAM_UNAVAILABLE", "第 21 关问答执行文件不可用，请重新构建后端");
    }
    if (!impl_->qaDataReady()) {
        throw unavailable("原始课程图谱 entity.txt 或 relation.txt 缺失或无法读取");
    }
    if (impl_->qa.status == QaConfigStatus::missing) {
        throw ApiError(503, "QA_CONFIG_MISSING", "后端缺少 DeepSeek 配置，请配置好模型地址、密钥和模型后重启服务");
    }
    if (impl_->qa.status == QaConfigStatus::invalid) {
        throw ApiError(503, "QA_CONFIG_INVALID", "后端无法读取有效的 DeepSeek 配置，请检查设置后重启服务");
    }
    std::unique_lock<std::mutex> lock(impl_->qaWorker, std::try_to_lock);
    if (!lock.owns_lock()) {
        throw ApiError(503, "QA_BUSY", "问答服务正在处理另一条问题，请稍后重试");
    }
    const RunDirectory run(impl_->workDir);
    return runQa(impl_->executor, impl_->qa, impl_->dataDir, run.path, question);
}

Response StockStore::erase(const std::string& code) {
    return impl_->mutate(Stage::deletion, code, std::nullopt);
}

Response StockStore::rename(const std::string& code, const std::string& companyName) {
    return impl_->mutate(Stage::modification, code, companyName);
}

Json StockStore::reset() {
    std::unique_lock<std::shared_mutex> lock(impl_->mutex);
    try {
        impl_->installOriginal();
    } catch (const std::exception&) {
        throw unavailable("无法从课程股票原件恢复工作副本，请检查文件是否存在且格式正确");
    }
    return {{"stockCount", impl_->stocks->size()}};
}

}  // namespace gui
