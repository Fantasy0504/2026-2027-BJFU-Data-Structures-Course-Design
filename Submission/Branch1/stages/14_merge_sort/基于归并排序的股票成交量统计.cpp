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
#include <unordered_map>
#include <utility>
#include <vector>

using namespace std;

constexpr int maxStocks = 5000;
constexpr int maxDailyVolumes = 5000;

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

struct DailyVolume {
    string date;
    double volume = 0.0;
};

struct SqListDailyVolume {
    DailyVolume* elem = nullptr;
    int length = 0;
};

void Merge(
    SqListDailyVolume& DL,
    DailyVolume* tempArray,
    int left,
    int mid,
    int right,
    int& kcn,
    int& rmn
) {
    int i = left;
    int j = mid + 1;
    int dest = left;
    while (i <= mid && j <= right) {
        ++kcn;
        if (DL.elem[i].volume <= DL.elem[j].volume) {
            tempArray[dest++] = DL.elem[i++];
        } else {
            tempArray[dest++] = DL.elem[j++];
        }
    }
    while (i <= mid) {
        tempArray[dest++] = DL.elem[i++];
    }
    while (j <= right) {
        tempArray[dest++] = DL.elem[j++];
    }
    // 每轮归并按写入临时数组的记录数累计 RMN。
    rmn += right - left + 1;
    for (int index = left; index <= right; ++index) {
        DL.elem[index] = tempArray[index];
    }
}

void MergeSort(
    SqListDailyVolume& DL,
    DailyVolume* tempArray,
    int left,
    int right,
    int& kcn,
    int& rmn
) {
    if (left >= right) {
        return;
    }
    const int mid = left + (right - left) / 2;
    MergeSort(DL, tempArray, left, mid, kcn, rmn);
    MergeSort(DL, tempArray, mid + 1, right, kcn, rmn);
    Merge(DL, tempArray, left, mid, right, kcn, rmn);
}

void industryDailyVolume(
    SqList& L,
    SqListDailyVolume& DL,
    string briname,
    int& kcn,
    int& rmn
) {
    DL.length = 0;
    unordered_map<string, int> datePositions;
    for (int i = 1; i <= L.length; ++i) {
        const stock& record = L.elem[i];
        if (record.briname != briname) {
            continue;
        }
        for (int day = 0; day < record.detail_count; ++day) {
            const stockdetail& detail = record.detail[day];
            const auto insertion = datePositions.emplace(detail.date, DL.length + 1);
            if (insertion.second) {
                if (DL.length == maxDailyVolumes) {
                    throw length_error("日期数超过顺序表容量 " + to_string(maxDailyVolumes));
                }
                DL.elem[++DL.length] = {detail.date, 0.0};
            }
            double& volume = DL.elem[insertion.first->second].volume;
            volume += detail.volume;
            if (!isfinite(volume)) {
                throw overflow_error("行业成交量汇总超出范围 " + detail.date);
            }
        }
    }
    if (DL.length > 1) {
        vector<DailyVolume> tempArray(static_cast<size_t>(DL.length) + 1);
        MergeSort(DL, tempArray.data(), 1, DL.length, kcn, rmn);
    }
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

        // histories 持有行情数组，股票记录引用对应的行情。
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

int main() {
    try {
        ifstream input("input.txt", ios::binary);
        if (!input) {
            throw runtime_error("无法打开输入文件 input.txt");
        }
        string briname;
        if (!(input >> briname)) {
            throw runtime_error("无法从 input.txt 读取行业编码");
        }

        vector<vector<stockdetail>> histories;
        vector<stock> stocks(1);
        ReadStocks(stocks, histories);
        SqList L{stocks.data(), static_cast<int>(stocks.size() - 1)};
        vector<DailyVolume> dailyVolumes(maxDailyVolumes + 1);
        SqListDailyVolume DL{dailyVolumes.data(), 0};
        int kcn = 0;
        int rmn = 0;
        industryDailyVolume(L, DL, briname, kcn, rmn);

        ofstream output("result.txt", ios::binary);
        if (!output) {
            throw runtime_error("无法打开输出文件 result.txt");
        }
        output << "总的关键字比较次数KCN为：" << kcn << '\n';
        output << "总的记录移动次数RMN为：" << rmn << '\n';
        output << fixed << setprecision(3);
        for (int i = 1; i <= DL.length; ++i) {
            output << DL.elem[i].date << ' ' << DL.elem[i].volume << '\n';
        }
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
