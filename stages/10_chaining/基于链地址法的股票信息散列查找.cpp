#include <cstddef>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

#define MAXSIZE 5000
constexpr int m = 400;
using namespace std;

// ==================== 数据结构定义 ====================

// 股票每日价格信息
typedef struct stockdetail {
    string date;             // 日期
    double openprice;        // 开盘价
    double closeprice;       // 收盘价
    double highest;          // 最高价
    double lowest;           // 最低价
    double volume;           // 成交量
    double turnover;         // 成交额
    string changerate;       // 换手率
    string risefallrate;     // 涨跌幅
    double risefallamount;   // 涨跌额
} stockdetail;

// 股票基本信息
typedef struct stock {
    string stockcode;        // 股票代码
    string indusname;        // 股票简称
    string sname;            // 英文名
    string briname;          // 行业编码
    string pricate;          // 一级门类
    string seccate;          // 二级门类
    string listexchange;     // 上市交易所
    string wholecompany;     // 公司全称
    string launchdate;       // 上市日期
    string provin;           // 省份
    string city;             // 城市
    string legalper;         // 法人
    string addr;             // 地址
    string url;              // 网址
    string email;            // 邮箱
    string callnum;          // 电话
    string mainbus;          // 主营业务
    string scopeofbus;       // 经营范围

    stockdetail* detail = nullptr; // 每日价格信息数组
    int detail_count = 0;          // 每日价格记录数量
} stock;

// 顺序表
struct SqList {
    stock* elem = nullptr;  // 股票数组，elem[1] ~ elem[length] 为有效数据，elem[0] 不用
    int length = 0;         // 股票数量
};

struct LNode {
    stock data;
    LNode* next;
};
using LinkList = LNode*;

// ==================== 函数声明 ====================

void InitList(SqList& L);
void ReadDetail(stock& s, string detailDir);
void ReadFile(SqList& L, string infoFilename, string detailDir);
void FreeList(SqList& L);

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
 * 初始化顺序表：为 elem 分配数组并把 length 置 0。
 *
 * @param L            （输出参数）待初始化的顺序表
 */
void InitList(SqList& L) {
    // 下标 0 留空，下标 1 到 MAXSIZE 可存放股票。
    stock* elem = new stock[MAXSIZE + 1];
    FreeList(L);  // 同时将 length 置为 0。
    L.elem = elem;
}

/**
 * 读取单支股票的每日行情，填入 s.detail 和 s.detail_count。
 *
 * @param s            （输出参数）要填充的股票记录
 * @param detailDir    每日行情文件所在目录（detail）
 */
void ReadDetail(stock& s, string detailDir) {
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
void ReadFile(SqList& L, string infoFilename, string detailDir) {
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

// ==================== 链地址散列表 ====================

int Hash(string sname) {
    constexpr int modulus = 397;
    int address = 0;
    int index = 0;
    // 逐项取余，避免长名称使下标的平方或累加值溢出。
    for (char character : sname) {
        const int code = static_cast<unsigned char>(character);
        address = (address + code * index * index) % modulus;
        index = (index + 1) % modulus;
    }
    return address;
}

void ListInsert(LinkList* H, stock s) {
    LNode* head = H == nullptr ? nullptr : H[Hash(s.sname)];
    if (head == nullptr) {
        throw std::logic_error("散列表尚未初始化");
    }

    // 每个桶有哨兵头结点。尾插保留原始数据在桶内的相对顺序。
    LinkList* link = &head->next;
    while (*link != nullptr) {
        if ((*link)->data.sname == s.sname) {
            return;
        }
        link = &(*link)->next;
    }
    *link = new LNode{std::move(s), nullptr};
}

static const stock* FindChainedRecord(const LNode* head, const string& key) {
    const LNode* node = head == nullptr ? nullptr : head->next;
    for (; node != nullptr; node = node->next) {
        if (node->data.sname == key) {
            return &node->data;
        }
    }
    return nullptr;
}

int SearchHL(LinkList* H, string key) {
    if (H == nullptr) {
        return -1;
    }
    const int bucket = Hash(key);
    return FindChainedRecord(H[bucket], key) == nullptr ? -1 : bucket;
}

double GetASL(LinkList* H, int bucketCount) {
    if (H == nullptr || bucketCount <= 0) {
        return 0.0;
    }

    long long comparisons = 0;
    long long records = 0;
    for (int bucket = 0; bucket < bucketCount; ++bucket) {
        const LNode* head = H[bucket];
        const LNode* node = head == nullptr ? nullptr : head->next;
        long long position = 0;
        for (; node != nullptr; node = node->next) {
            ++position;
            comparisons += position;
        }
        records += position;
    }
    return records == 0 ? 0.0 : static_cast<double>(comparisons) / static_cast<double>(records);
}

// 输出股票的全部信息，价格、成交量等浮点数保留 3 位小数。
void Print(const stock& s, ostream& out) {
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

    for (int i = 0; i < s.detail_count; ++i) {
        const stockdetail& d = s.detail[i];
        out << "日期: " << d.date
            << fixed << setprecision(3)
            << " 开盘价: " << d.openprice
            << " 收盘价: " << d.closeprice
            << " 最高价: " << d.highest
            << " 最低价: " << d.lowest
            << " 成交量: " << d.volume
            << " 成交额: " << d.turnover
            << " 换手率: " << d.changerate
            << " 涨跌幅: " << d.risefallrate
            << " 涨跌额: " << d.risefallamount << '\n';
    }
}

// ==================== 释放散列链和顺序表 ====================

static void ReleaseChains(LinkList* H, int bucketCount) noexcept {
    for (int bucket = 0; bucket < bucketCount; ++bucket) {
        LinkList& first = H[bucket]->next;
        while (first != nullptr) {
            LNode* node = first;
            first = node->next;
            delete node;
        }
    }
}

void FreeList(SqList& L) {

    if (L.elem == nullptr) {
        L.length = 0;
        return;
    }

    // 释放每支股票的每日价格数组
    for (int i = 1; i <= L.length; ++i) {
        delete[] L.elem[i].detail;
    }

    // 释放股票数组
    delete[] L.elem;
    L.elem = nullptr;
    L.length = 0;
}

// ==================== 主函数 ====================

int main() {
    SqList L;
    LNode heads[m]{};
    LinkList H[m];
    for (int bucket = 0; bucket < m; ++bucket) {
        H[bucket] = &heads[bucket];
    }
    int status = 0;
    try {
        ifstream fin("input.txt", ios::binary);
        if (!fin) {
            throw runtime_error("无法打开输入文件 input.txt");
        }
        string sname;
        if (!getline(fin, sname)) {
            throw runtime_error("无法从 input.txt 读取股票英文名");
        }
        if (!sname.empty() && sname.back() == '\r') {
            sname.pop_back();
        }
        fin.close();

        InitList(L);
        ReadFile(L, "stocks.txt", "detail");
        for (int i = 1; i <= L.length; ++i) {
            // 链结点拷贝基本字段，行情数组由顺序表统一持有。
            ListInsert(H, L.elem[i]);
        }
        const stock* record = FindChainedRecord(H[Hash(sname)], sname);

        ofstream fout("result.txt", ios::binary);
        if (!fout) {
            throw runtime_error("无法打开输出文件 result.txt");
        }
        if (record == nullptr) {
            fout << "查找失败\n";
        } else {
            Print(*record, fout);
            fout << "ASL为：" << fixed << setprecision(2) << GetASL(H, m) << '\n';
        }
        fout.close();
        if (!fout) {
            throw runtime_error("写入 result.txt 失败");
        }
    } catch (const exception& error) {
        cerr << error.what() << '\n';
        status = 1;
    }
    ReleaseChains(H, m);
    FreeList(L);
    return status;
}
