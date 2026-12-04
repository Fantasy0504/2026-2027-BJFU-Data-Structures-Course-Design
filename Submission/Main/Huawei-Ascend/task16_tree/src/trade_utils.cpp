#include "trade_utils.hpp"
#include <algorithm>
#include <climits>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace std;

// 文件解析与筛选属于输入准备，树的核心计算在 bi_tree.cpp 中。
// 读取并校验交易文件的表头和字段，将记录保存到输入数组中。
void LoadTrades(const string &path, vector<trades> &all)
{
    ifstream in(path.c_str());
    if (!in)
        throw runtime_error("cannot open data file: " + path);
    string line, token, extra;
    if (!getline(in, line))
        throw runtime_error("empty data file");
    if (line.size() >= 3 && line.substr(0, 3) == "\xEF\xBB\xBF")
        line = line.substr(3);
    const char *fields[7] = {"trade_id", "stockcode", "date", "time",
                             "volume_t", "price", "turnover_t"};
    istringstream header(line);
    for (int i = 0; i < 7; i++) {
        if (!(header >> token) || token != fields[i])
            throw runtime_error("unexpected header in trades.txt");
    }
    if (header >> extra)
        throw runtime_error("unexpected extra header field");
    all.clear();
    all.reserve(MAX_RECORDS);
    int lineNumber = 1;
    while (getline(in, line)) {
        lineNumber++;
        if (line.find_first_not_of(" \t\r\n") == string::npos)
            continue;
        trades record;
        istringstream row(line);
        if (!(row >> record.trade_id >> record.stockcode >> record.date >> record.time
                  >> record.volume_t >> record.price >> record.turnover_t) || (row >> extra)) {
            ostringstream message;
            message << "invalid data at line " << lineNumber;
            throw runtime_error(message.str());
        }
        // 先转换乘数，再相乘，避免 int 类型的中间乘积溢出。
        long long expected = (long long)record.volume_t * record.price;
        if (record.trade_id <= 0 || record.date.size() != 8 ||
            record.time < 0 || record.time >= 86400000000000LL ||
            record.volume_t <= 0 || record.price <= 0 || record.turnover_t != expected)
            throw runtime_error("invalid trade field value");
        if ((int)all.size() >= MAX_RECORDS)
            throw runtime_error("file exceeds MAX_RECORDS");
        all.push_back(record);
    }
    if (all.empty())
        throw runtime_error("no trade records");
}

// 比较两条成交记录的时间，为稳定排序提供判断条件。
static bool EarlierTrade(const trades &a, const trades &b)
{
    return a.time < b.time;
}

// 查找目标成交，筛选同一股票当日记录，并确定排序后的目标位置。
bool SelectDay(const vector<trades> &all, int tradeId,
               vector<trades> &A, int &targetPosition)
{
    int found = -1;
    for (int i = 0; i < (int)all.size(); i++) {
        if (all[i].trade_id == tradeId) {
            found = i;
            break;
        }
    }
    if (found == -1)
        return false;
    A.clear();
    for (int i = 0; i < (int)all.size(); i++) {
        if (all[i].stockcode == all[found].stockcode && all[i].date == all[found].date)
            A.push_back(all[i]);
    }
    // 相同时间的记录保持在文件中出现的先后顺序。
    stable_sort(A.begin(), A.end(), EarlierTrade);
    long long volume = 0;
    long long turnover = 0;
    targetPosition = -1;
    for (int i = 0; i < (int)A.size(); i++) {
        if (volume > INT_MAX - A[i].volume_t ||
            turnover > LLONG_MAX - A[i].turnover_t)
            throw runtime_error("daily totals exceed the specified field types");
        volume += A[i].volume_t;
        turnover += A[i].turnover_t;
        if (A[i].trade_id == tradeId)
            targetPosition = i;
    }
    return targetPosition >= 0;
}

// 独立的线性累加仅用于检查，不代替 CPU 树算法或 NPU 结果。
vector<PrefixValue> ReferencePrefixes(const vector<trades> &A, int leaves)
{
    vector<PrefixValue> result(leaves);
    PrefixValue running = {0, 0};
    for (int i = 0; i < leaves; i++) {
        if (i < (int)A.size()) {
            running.volume_t += A[i].volume_t;
            running.turnover_t += A[i].turnover_t;
        }
        result[i] = running;
    }
    return result;
}

// 由输入的区间和检查 B，由输入的累计值检查 C；也检查内部结点。
void CheckCpuTree(const vector<PrefixValue> &reference, int leaves)
{
    int count = leaves;
    int span = 1;
    while (count >= 1) {
        for (int j = 1; j <= count; j++) {
            int current = TreeIndex(count, j);
            int first = (j - 1) * span;
            int last = j * span - 1;
            PrefixValue subtree = reference[last];
            if (first > 0) {
                subtree.volume_t -= reference[first - 1].volume_t;
                subtree.turnover_t -= reference[first - 1].turnover_t;
            }
            if (B[current].volume_t != subtree.volume_t ||
                B[current].turnover_t != subtree.turnover_t ||
                C[current].volume_t != reference[last].volume_t ||
                C[current].turnover_t != reference[last].turnover_t)
                throw runtime_error("CPU array tree value check failed");
        }
        count = count / 2;
        span = span * 2;
    }
}

// 将累计成交额换算为美元，再除以累计成交量得到 VWAP。
double CalcVwap(const PrefixValue &sum)
{
    if (sum.volume_t <= 0)
        throw runtime_error("invalid cumulative volume");
    double turnover = sum.turnover_t / 10000.0;
    return turnover / sum.volume_t;
}

// 计算累计 VWAP，并从卖方视角比较成交价、返回交易评价。
string EvaluateTrade(const trades &target, const PrefixValue &sum)
{
    double price = target.price / 10000.0;
    double vwap = 0;
    if (sum.volume_t <= 0)
        throw runtime_error("invalid cumulative volume");
    double turnover = sum.turnover_t / 10000.0;
    int volume = sum.volume_t;
    // 使用累计成交额与累计成交量计算 VWAP，再按卖方规则比较。

    // TODO 5A: 计算累计 VWAP，并按卖方视角返回评价结果。
    vwap = turnover / volume;
    (void)price;
    (void)vwap;
    long long priceAmount = static_cast<long long>(target.price) * volume;
    if (priceAmount > sum.turnover_t)
    {
        return "投资成功";
    }
    return "投资失败";
    // END TODO 5A

}

// 读取单调时钟并换算为微秒，用于统计算法执行时间。
double NowUs()
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0)
        throw runtime_error("clock_gettime failed");
    return (double)t.tv_sec * 1000000.0 + t.tv_nsec / 1000.0;
}

// 设置数据文件、核数、设备编号及计时参数的默认值。
Options::Options() : dataPath("trades.txt"), tradeId(0), cores(32), device(0),
                     warmup(2), repeat(10), hasTradeId(false), diagnostic(false) {}

// 将参数文本转换为整数，拒绝无效整数或多余字符。
static int ParseInt(const string &text)
{
    istringstream in(text);
    int value;
    char extra;
    if (!(in >> value) || (in >> extra))
        throw runtime_error("invalid integer argument: " + text);
    return value;
}

// 解析命令行选项，并检查交易编号、核数和计时参数的有效性。
Options ParseArgs(int argc, char **argv)
{
    Options opt;
    for (int i = 1; i < argc; i++) {
        string name(argv[i]);
        if (name == "--diagnostic") {
            opt.diagnostic = true;
            continue;
        }
        if (i + 1 >= argc)
            throw runtime_error("missing value: " + name);
        string value(argv[++i]);
        if (name == "--data") opt.dataPath = value;
        else if (name == "--csv") opt.csvPath = value;
        else if (name == "--trade-id") {
            opt.tradeId = ParseInt(value);
            opt.hasTradeId = true;
        } else if (name == "--cores") opt.cores = ParseInt(value);
        else if (name == "--device") opt.device = ParseInt(value);
        else if (name == "--warmup") opt.warmup = ParseInt(value);
        else if (name == "--repeat") opt.repeat = ParseInt(value);
        else throw runtime_error("unknown option: " + name);
    }
    // 核数取 1、2、4、8、16、32，与教材的 2 的幂假设一致。
    if (opt.cores < 1 || opt.cores > MAX_CORE_NUM ||
        (opt.cores & (opt.cores - 1)) != 0 || opt.device < 0 ||
        opt.warmup < 0 || opt.repeat < 1)
        throw runtime_error("invalid cores/device/warmup/repeat");
    if (!opt.hasTradeId && !(cin >> opt.tradeId))
        throw runtime_error("please input a trade_id");
    return opt;
}

// 将交易评价、累计结果和平均耗时写入本次运行的 CSV 文件。
void WriteMetrics(const string &path, const char *implementation,
                  const Options &opt, int n, int leaves, int targetPosition,
                  int activeCores, const PrefixValue &sum, double avgUs,
                  const string &decision, bool pass)
{
    if (path.empty())
        return;
    ofstream out(path.c_str());
    if (!out)
        throw runtime_error("cannot write CSV: " + path);
    string status;
    if (pass) status = "PASS";
    else status = "FAIL";
    // 保留原来的结果字段，后续 Notebook 检查可直接读取。
    out << "implementation,trade_id,n,padded_leaves,target_position,requested_cores,cores,"
           "volume_sum,turnover_sum,vwap,decision,avg_us,status\n";
    out << implementation << ',' << opt.tradeId << ',' << n << ',' << leaves
        << ',' << targetPosition << ',' << opt.cores << ',' << activeCores << ','
        << sum.volume_t << ',' << sum.turnover_t << ',' << fixed << setprecision(8)
        << CalcVwap(sum) << ',' << decision << ',' << setprecision(3) << avgUs
        << ',' << status << '\n';
}
