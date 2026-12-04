#include <cstddef>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

using namespace std;
namespace fs = std::filesystem;

#define MAXSIZE 5000

// ==================== 数据结构定义 ====================

struct stockdetail {
    string date;
    double openprice = 0;
    double closeprice = 0;
    double highest = 0;
    double lowest = 0;
    double volume = 0;
    double turnover = 0;
    string changerate;
    string risefallrate;
    double risefallamount = 0;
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
    stock* elem = nullptr;   // elem[1] ~ elem[length] 为有效数据，elem[0] 不用
    int length = 0;
};

void FreeList(SqList& L);

// ==================== 初始化与释放 ====================

// 使用下标 1 ~ MAXSIZE 存储股票
void InitList(SqList& L) {
    stock* elem = new stock[MAXSIZE + 1];
    FreeList(L);
    L.elem = elem;
}

void FreeList(SqList& L) {
    if (L.elem != nullptr) {
        for (int i = 1; i <= L.length; i++) {
            delete[] L.elem[i].detail;
            L.elem[i].detail = nullptr;
        }
        delete[] L.elem;
    }

    L.elem = nullptr;
    L.length = 0;
}

// ==================== 文本解析 ====================

using TextFile = unique_ptr<FILE, int (*)(FILE*)>;

static bool ReadLine(const TextFile& file, string& line) {
    line.clear();
    int ch;
    while ((ch = fgetc(file.get())) != EOF && ch != '\n') {
        line.push_back(static_cast<char>(ch));
    }
    // 发生读取错误时让调用者用 ferror 报告，正常 EOF 前的最后一行仍可返回。
    if (ch == EOF && (ferror(file.get()) || line.empty())) {
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return true;
}

static double ParseNumber(const string& text) {
    size_t end = 0;
    const double number = stod(text, &end);
    if (text.find_first_not_of(" \t", end) != string::npos) {
        throw invalid_argument("数值字段包含多余字符");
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
    // 最后一个字段应读到行尾，尚未到行尾说明有多余的分号。
    if (!row.eof()) {
        throw invalid_argument("行情记录应有 10 个字段");
    }

    stockdetail d;
    d.date = std::move(fields[0]);
    d.openprice = ParseNumber(fields[1]);
    d.closeprice = ParseNumber(fields[2]);
    d.highest = ParseNumber(fields[3]);
    d.lowest = ParseNumber(fields[4]);
    d.volume = ParseNumber(fields[5]);
    d.turnover = ParseNumber(fields[6]);
    d.changerate = std::move(fields[7]);
    d.risefallrate = std::move(fields[8]);
    d.risefallamount = ParseNumber(fields[9]);
    return d;
}

/**
 * 读取单支股票的每日行情，填入 s.detail 和 s.detail_count。
 *
 * @param s            （输出参数）要填充的股票记录
 * @param detailDir    每日行情文件所在目录（detail）
 */
void ReadDetail(stock& s, const string& detailDir) {
    const string filename = detailDir + "/" + s.stockcode + ".txt";
    TextFile file(fopen(filename.c_str(), "rb"), &fclose);
    if (!file) {
        throw runtime_error("无法打开行情文件 " + filename);
    }

    // 第一遍统计有效行数，为行情数组分配恰好需要的空间。
    int count = 0;
    string line;
    while (ReadLine(file, line)) {
        if (line.empty()) {
            continue;
        }
        if (count == numeric_limits<int>::max()) {
            throw runtime_error("行情记录太多，无法用 detail_count 保存 " + filename);
        }
        ++count;
    }
    if (ferror(file.get())) {
        throw runtime_error("读取行情文件失败 " + filename);
    }

    // 临时管理新数组，读取或解析抛出异常时会自动释放。
    unique_ptr<stockdetail[]> details;
    if (count > 0) {
        details = make_unique<stockdetail[]>(static_cast<size_t>(count));
    }
    if (fseek(file.get(), 0, SEEK_SET) != 0) {
        throw runtime_error("无法重新读取行情文件 " + filename);
    }

    int index = 0;
    size_t lineNumber = 0;
    while (ReadLine(file, line)) {
        ++lineNumber;
        if (line.empty()) {
            continue;
        }
        if (index == count) {
            throw runtime_error("两次读取所得行情行数不同 " + filename);
        }
        try {
            details[static_cast<size_t>(index)] = ParseDetailLine(line);
        } catch (const logic_error& error) {
            throw runtime_error(filename + " 第 " + to_string(lineNumber) +
                                " 行行情格式错误。" + error.what());
        }
        ++index;
    }
    if (ferror(file.get())) {
        throw runtime_error("读取行情文件失败 " + filename);
    }
    if (index != count) {
        throw runtime_error("两次读取所得行情行数不同 " + filename);
    }

    // 读完后将新数组交给 stock，由 FreeList 统一释放。
    delete[] s.detail;
    s.detail = details.release();
    s.detail_count = count;
}

/**
 * 从股票基本信息文件读取全部记录及每日行情，按顺序存入顺序表 L。
 *
 * @param L            （输出参数）保存结果的顺序表
 * @param infoFilename 股票基本信息文件名（stocks.txt）
 * @param detailDir    每日行情目录（detail）
 */
void ReadFile(SqList& L, const string& infoFilename, const string& detailDir) {
    if (L.elem == nullptr) {
        throw runtime_error("顺序表尚未初始化");
    }
    TextFile file(fopen(infoFilename.c_str(), "rb"), &fclose);
    if (!file) {
        throw runtime_error("无法打开股票基本信息文件 " + infoFilename);
    }

    stock current;
    bool hasFields = false;
    auto appendStock = [&]() {
        if (!hasFields) {
            return;
        }
        if (current.stockcode.empty()) {
            throw runtime_error("股票记录缺少 CODE " + infoFilename);
        }
        if (L.length >= MAXSIZE) {
            throw runtime_error("股票数超过顺序表容量 " + to_string(MAXSIZE));
        }

        stock& next = L.elem[L.length + 1];
        next = std::move(current);
        ReadDetail(next, detailDir);
        ++L.length;  // 行情读取成功后，这条记录才成为顺序表的有效元素。
        current = stock{};
        hasFields = false;
    };

    string line;
    while (ReadLine(file, line)) {
        if (line == "#") {
            appendStock();
            continue;
        }
        if (line.empty()) {
            continue;
        }

        const size_t colon = line.find(':');
        if (colon == string::npos) {
            throw runtime_error("股票基本信息字段缺少冒号 " + infoFilename);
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
    if (ferror(file.get())) {
        throw runtime_error("读取股票基本信息文件失败 " + infoFilename);
    }
    appendStock();  // 文件结尾也可能结束一条股票记录。
}

// ==================== 保存股票基本信息 ====================

void SaveFile(const SqList& L, const string& filename) {

    ofstream fout(fs::path(filename), ios::binary);

    if (!fout.is_open()) {
        throw runtime_error("无法打开股票基本信息输出文件 " + filename);
    }

    for (int i = 1; i <= L.length; i++) {

        const stock& s = L.elem[i];

        if (i > 1) {
            fout << "#\n";
        }

        fout << "CODE:" << s.stockcode << "\n";
        fout << "股票简称:" << s.indusname << "\n";
        fout << "英文名:" << s.sname << "\n";
        fout << "机构名称:" << s.wholecompany << "\n";
        fout << "上市交易所:" << s.listexchange << "\n";
        fout << "行业编码:" << s.briname << "\n";
        fout << "行业大类:" << s.pricate << "\n";
        fout << "行业二级类:" << s.seccate << "\n";
        fout << "上市日期:" << s.launchdate << "\n";
        fout << "省份:" << s.provin << "\n";
        fout << "城市:" << s.city << "\n";
        fout << "法人:" << s.legalper << "\n";
        fout << "地址:" << s.addr << "\n";
        fout << "网址:" << s.url << "\n";
        fout << "邮箱:" << s.email << "\n";
        fout << "电话:" << s.callnum << "\n";
        fout << "主营业务:" << s.mainbus << "\n";
        fout << "经营范围:" << s.scopeofbus << "\n";
    }

    fout.close();
    if (!fout) {
        throw runtime_error("写入股票基本信息失败 " + filename);
    }
}

// ==================== 保存每日行情 ====================

void SaveDetail(const SqList& L, const string& detailDir) {

    fs::create_directories(fs::path(detailDir));

    for (int i = 1; i <= L.length; i++) {

        const stock& s = L.elem[i];

        fs::path filename =
            fs::path(detailDir) / (s.stockcode + ".txt");

        ofstream fout(filename, ios::binary);

        if (!fout.is_open()) {
            throw runtime_error("无法打开行情输出文件 " + filename.string());
        }

        fout << fixed << setprecision(3);

        for (int j = 0; j < s.detail_count; j++) {

            const stockdetail& d = s.detail[j];

            fout << d.date << ";"
                 << d.openprice << ";"
                 << d.closeprice << ";"
                 << d.highest << ";"
                 << d.lowest << ";"
                 << d.volume << ";"
                 << d.turnover << ";"
                 << d.changerate << ";"
                 << d.risefallrate << ";"
                 << d.risefallamount;

            if (j < s.detail_count - 1) {
                fout << "\n";
            }
        }

        fout.close();
        if (!fout) {
            throw runtime_error("写入行情失败 " + filename.string());
        }
    }
}

// ==================== 删除股票 ====================

/**
 * 按股票简称删除第一条匹配记录。成功时返回独立副本，
 * 调用方负责分别释放副本的 detail 数组和 stock 对象。
 */
stock* DeleteStock(SqList& L, string indusname) {
    if (L.elem == nullptr) {
        return nullptr;
    }

    int pos = 1;
    while (pos <= L.length && L.elem[pos].indusname != indusname) {
        ++pos;
    }
    if (pos > L.length) {
        return nullptr;
    }

    stock& target = L.elem[pos];
    auto deleted = make_unique<stock>(target);
    // 结构体复制会复制指针值。副本只接管自己分配的行情数组。
    deleted->detail = nullptr;
    deleted->detail_count = 0;
    if (target.detail_count > 0) {
        auto details = make_unique<stockdetail[]>(static_cast<size_t>(target.detail_count));
        for (size_t i = 0; i < static_cast<size_t>(target.detail_count); ++i) {
            details[i] = target.detail[i];
        }
        deleted->detail = details.release();
        deleted->detail_count = target.detail_count;
    }

    // 深拷贝完成后才修改原表。前移时显式移交裸指针的所有权。
    delete[] target.detail;
    target.detail = nullptr;
    target.detail_count = 0;
    for (int i = pos; i < L.length; ++i) {
        L.elem[i] = std::move(L.elem[i + 1]);
        L.elem[i + 1].detail = nullptr;
        L.elem[i + 1].detail_count = 0;
    }
    L.elem[L.length] = stock{};
    --L.length;
    return deleted.release();
}

// ==================== 检查删除结果 ====================

bool CheckStock(const SqList& L, const string& indusname) {

    for (int i = 1; i <= L.length; i++) {
        if (L.elem[i].indusname == indusname) {
            return false;
        }
    }

    return true;
}

// ==================== 输出被删除的股票 ====================

// 输出到文件流，不使用 cout
void Print(const stock* s, ostream& out) {

    if (s == nullptr) {
        return;
    }

    out << "股票代码: " << s->stockcode << '\n';
    out << "股票简称: " << s->indusname << '\n';
    out << "英文名: " << s->sname << '\n';
    out << "行业编码: " << s->briname << '\n';
    out << "一级门类: " << s->pricate << '\n';
    out << "二级门类: " << s->seccate << '\n';
    out << "上市交易所: " << s->listexchange << '\n';
    out << "公司全称: " << s->wholecompany << '\n';
    out << "上市日期: " << s->launchdate << '\n';
    out << "省份: " << s->provin << '\n';
    out << "城市: " << s->city << '\n';
    out << "法人: " << s->legalper << '\n';
    out << "地址: " << s->addr << '\n';
    out << "网址: " << s->url << '\n';
    out << "邮箱: " << s->email << '\n';
    out << "电话: " << s->callnum << '\n';
    out << "主营业务: " << s->mainbus << '\n';
    out << "经营范围: " << s->scopeofbus << '\n';

    out << fixed << setprecision(3);

    for (int i = 0; i < s->detail_count; i++) {

        const stockdetail& d = s->detail[i];

        out << "日期: " << d.date
            << " 开盘价: " << d.openprice
            << " 收盘价: " << d.closeprice
            << " 最高价: " << d.highest
            << " 最低价: " << d.lowest
            << " 成交量: " << d.volume
            << " 成交额: " << d.turnover
            << " 换手率: " << d.changerate
            << " 涨跌幅: " << d.risefallrate
            << " 涨跌额: " << d.risefallamount
            << '\n';
    }
}

// ==================== 主函数 ====================

int main() {
    SqList L;
    stock* deleted = nullptr;
    int status = 0;
    try {
        TextFile input(fopen("input.txt", "rb"), &fclose);
        if (!input) {
            throw runtime_error("无法打开 input.txt");
        }
        string indusname;
        if (!ReadLine(input, indusname)) {
            throw runtime_error("无法从 input.txt 读取股票简称");
        }
        input.reset();

        InitList(L);
        ReadFile(L, "stocks.txt", "detail");
        deleted = DeleteStock(L, indusname);

        ofstream result("result.txt", ios::binary);
        if (!result) {
            throw runtime_error("无法打开 result.txt");
        }
        if (deleted != nullptr) {
            SaveFile(L, "new_stocks.txt");
            Print(deleted, result);
        } else {
            result << "删除失败\n";
        }
        result.close();
        if (!result) {
            throw runtime_error("写入 result.txt 失败");
        }
    } catch (const exception& error) {
        cerr << error.what() << '\n';
        status = 1;
    }
    if (deleted != nullptr) {
        delete[] deleted->detail;
        delete deleted;
    }
    FreeList(L);
    return status;
}
