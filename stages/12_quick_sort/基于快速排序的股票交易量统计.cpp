#include <cmath>
#include <cstddef>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std;

constexpr int maxStocks = 5000;

struct stockdetail {
    string date;
    double openprice;
    double closeprice;
    double highest;
    double lowest;
    double volume;
    double turnover;
    string changerate;
    string risefallrate;
    double risefallamount;
};

struct stock {
    string stockcode;
    string indusname;
    string sname;
    string briname;
    string pricate;
    string seccate;
    string listexchange;
    string wholecompany;
    string launchdate;
    string provin;
    string city;
    string legalper;
    string addr;
    string url;
    string email;
    string callnum;
    string mainbus;
    string scopeofbus;
    stockdetail* detail = nullptr;
    int detail_count = 0;
};

struct SqList {
    stock* elem = nullptr;
    int length = 0;
};

struct SortRecord {
    stock* stockPtr = nullptr;
    int detailIndex = -1;
};

struct SortList {
    SortRecord* elem = nullptr;
    int length = 0;
};

void FilterStocksByCityAndDate(
    SqList& L,
    SortList& SL,
    const string& targetCity,
    const string& targetDate
) {
    SL.length = 0;
    for (int i = 1; i <= L.length; ++i) {
        stock& record = L.elem[i];
        if (record.city != targetCity) {
            continue;
        }
        for (int day = 0; day < record.detail_count; ++day) {
            if (record.detail[day].date == targetDate) {
                SL.elem[++SL.length] = {&record, day};
                break;
            }
        }
    }
}

static double SelectedVolume(const SortRecord& record) {
    return record.stockPtr->detail[record.detailIndex].volume;
}

int Partition(
    SortList& SL,
    int low,
    int high,
    int& kcn,
    int& rmn
) {
    SL.elem[0] = SL.elem[low];
    ++rmn;
    const double pivot = SelectedVolume(SL.elem[0]);
    while (low < high) {
        while (low < high) {
            ++kcn;
            if (SelectedVolume(SL.elem[high]) < pivot) {
                break;
            }
            --high;
        }
        // 指针相遇时，填坑的自赋值同样计入移动次数。
        SL.elem[low] = SL.elem[high];
        ++rmn;
        while (low < high) {
            ++kcn;
            if (SelectedVolume(SL.elem[low]) > pivot) {
                break;
            }
            ++low;
        }
        SL.elem[high] = SL.elem[low];
        ++rmn;
    }
    SL.elem[low] = SL.elem[0];
    ++rmn;
    return low;
}

static void QuickSortRange(SortList& SL, int low, int high, int& kcn, int& rmn) {
    if (low >= high) {
        return;
    }
    const int pivot = Partition(SL, low, high, kcn, rmn);
    QuickSortRange(SL, low, pivot - 1, kcn, rmn);
    QuickSortRange(SL, pivot + 1, high, kcn, rmn);
}

void QuickSort(
    SortList& SL,
    int& kcn,
    int& rmn
) {
    QuickSortRange(SL, 1, SL.length, kcn, rmn);
}

static void TrimCarriageReturn(string& line) {
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
}

static double ParseNumber(const string& field) {
    size_t end = 0;
    const double number = stod(field, &end);
    if (!isfinite(number) || field.find_first_not_of(" \t", end) != string::npos) {
        throw invalid_argument("无效数值字段");
    }
    return number;
}

static stockdetail ParseDetailLine(const string& line) {
    istringstream row(line);
    string fields[10];
    for (string& field : fields) {
        if (!getline(row, field, ';')) {
            throw invalid_argument("行情记录应有 10 个字段");
        }
    }
    if (!row.eof()) {
        throw invalid_argument("行情记录应有 10 个字段");
    }

    return {std::move(fields[0]), ParseNumber(fields[1]), ParseNumber(fields[2]),
            ParseNumber(fields[3]), ParseNumber(fields[4]), ParseNumber(fields[5]),
            ParseNumber(fields[6]), std::move(fields[7]), std::move(fields[8]),
            ParseNumber(fields[9])};
}

static vector<stockdetail> ReadDetails(const string& filename) {
    ifstream file(filename, ios::binary);
    if (!file) {
        throw runtime_error("无法打开行情文件 " + filename);
    }

    vector<stockdetail> records;
    string line;
    size_t lineNumber = 0;
    while (getline(file, line)) {
        ++lineNumber;
        TrimCarriageReturn(line);
        if (line.empty()) {
            continue;
        }
        try {
            records.push_back(ParseDetailLine(line));
        } catch (const logic_error& error) {
            throw runtime_error(filename + " 第 " + to_string(lineNumber) +
                                " 行行情格式错误。" + error.what());
        }
    }
    if (file.bad() || !file.eof()) {
        throw runtime_error("读取行情文件失败 " + filename);
    }
    if (records.size() > static_cast<size_t>(numeric_limits<int>::max())) {
        throw runtime_error("行情记录太多，无法用 detail_count 保存 " + filename);
    }
    return records;
}

static void ReadStocks(vector<stock>& stocks, vector<vector<stockdetail>>& histories) {
    ifstream file("stocks.txt", ios::binary);
    if (!file) {
        throw runtime_error("无法打开股票基本信息文件 stocks.txt");
    }

    stock current;
    bool hasFields = false;
    auto appendStock = [&] {
        if (!hasFields) {
            return;
        }
        if (current.stockcode.empty()) {
            throw runtime_error("stocks.txt 中的股票记录缺少 CODE");
        }
        if (stocks.size() > static_cast<size_t>(maxStocks)) {
            throw runtime_error("股票数超过顺序表容量 " + to_string(maxStocks));
        }

        // histories 持有行情数组，排序记录借用加载完成后的股票和行情。
        histories.push_back(ReadDetails("detail/" + current.stockcode + ".txt"));
        current.detail = histories.back().data();
        current.detail_count = static_cast<int>(histories.back().size());
        stocks.push_back(std::move(current));
        current = stock{};
        hasFields = false;
    };

    string line;
    bool firstLine = true;
    while (getline(file, line)) {
        TrimCarriageReturn(line);
        if (firstLine && line.compare(0, 3, "\xEF\xBB\xBF") == 0) {
            line.erase(0, 3);
        }
        firstLine = false;
        if (line == "#") {
            appendStock();
            continue;
        }
        if (line.empty()) {
            continue;
        }

        const size_t colon = line.find(':');
        if (colon == string::npos) {
            throw runtime_error("stocks.txt 中的股票字段缺少冒号");
        }
        const string field = line.substr(0, colon);
        const string value = line.substr(colon + 1);
        hasFields = true;

        if (field == "CODE") current.stockcode = value;
        else if (field == "股票简称") current.indusname = value;
        else if (field == "英文名") current.sname = value;
        else if (field == "行业编码") current.briname = value;
        else if (field == "行业大类") current.pricate = value;
        else if (field == "行业二级类") current.seccate = value;
        else if (field == "上市交易所") current.listexchange = value;
        else if (field == "机构名称") current.wholecompany = value;
        else if (field == "上市日期") current.launchdate = value;
        else if (field == "省份") current.provin = value;
        else if (field == "城市") current.city = value;
        else if (field == "法人") current.legalper = value;
        else if (field == "地址") current.addr = value;
        else if (field == "网址") current.url = value;
        else if (field == "邮箱") current.email = value;
        else if (field == "电话") current.callnum = value;
        else if (field == "主营业务") current.mainbus = value;
        else if (field == "经营范围") current.scopeofbus = value;
    }
    if (file.bad() || !file.eof()) {
        throw runtime_error("读取股票基本信息文件 stocks.txt 失败");
    }
    appendStock();
}

static void PrintRecord(const SortRecord& record, ostream& out) {
    const stock& s = *record.stockPtr;
    const stockdetail& d = s.detail[record.detailIndex];
    out << "股票代码: " << s.stockcode << '\n';
    out << "股票简称: " << s.indusname << '\n';
    out << "英文名: " << s.sname << '\n';
    out << "行业编码: " << s.briname << '\n';
    out << "一级门类: " << s.pricate << '\n';
    out << "二级门类: " << s.seccate << '\n';
    out << "上市交易所: " << s.listexchange << '\n';
    out << "公司全称: " << s.wholecompany << '\n';
    out << "上市日期: " << s.launchdate << '\n';
    out << "省份: " << s.provin << '\n';
    out << "城市: " << s.city << '\n';
    out << "法人: " << s.legalper << '\n';
    out << "地址: " << s.addr << '\n';
    out << "网址: " << s.url << '\n';
    out << "邮箱: " << s.email << '\n';
    out << "电话: " << s.callnum << '\n';
    out << "主营业务: " << s.mainbus << '\n';
    out << "经营范围: " << s.scopeofbus << '\n';
    out << "日期: " << d.date << " 成交量: " << fixed << setprecision(3) << d.volume << '\n';
    out << "----------------------------\n";
}

int main() {
    try {
        ifstream input("input.txt", ios::binary);
        if (!input) {
            throw runtime_error("无法打开输入文件 input.txt");
        }
        string targetDate;
        string targetCity;
        if (!(input >> targetDate >> targetCity)) {
            throw runtime_error("无法从 input.txt 读取日期和城市");
        }

        vector<vector<stockdetail>> histories;
        vector<stock> stocks(1);
        ReadStocks(stocks, histories);
        SqList L{stocks.data(), static_cast<int>(stocks.size() - 1)};
        vector<SortRecord> selected(stocks.size());
        SortList SL{selected.data(), 0};
        FilterStocksByCityAndDate(L, SL, targetCity, targetDate);

        int kcn = 0;
        int rmn = 0;
        QuickSort(SL, kcn, rmn);

        ofstream output("result.txt", ios::binary);
        if (!output) {
            throw runtime_error("无法打开输出文件 result.txt");
        }
        for (int i = 1; i <= SL.length; ++i) {
            PrintRecord(SL.elem[i], output);
        }
        output << "总的关键字比较次数KCN为：" << kcn << '\n';
        output << "总的记录移动次数RMN为：" << rmn << '\n';
        output.close();
        if (!output) {
            throw runtime_error("写入 result.txt 失败");
        }
    } catch (const exception& error) {
        cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
