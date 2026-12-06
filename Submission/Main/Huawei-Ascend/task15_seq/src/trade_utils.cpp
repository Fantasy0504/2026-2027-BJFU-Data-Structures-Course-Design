#include "trade_utils.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <stdexcept>
#include <climits>
#include <ctime>
using namespace std;

// 识别空白行，文件解析时跳过这些行。
static bool IsBlank(const string &line)
{
    return line.find_first_not_of(" \t\r\n") == string::npos;
}

// 先检查表头和容量，再解析记录，最后调用顺序表构建操作。
void LoadTrades(const string &path, SqList &list)
{
    ifstream in(path.c_str());
    if (!in) throw runtime_error("cannot open trades.txt: " + path);
    string line, token, extra;
    if (!getline(in, line)) throw runtime_error("empty data file");
    const char *names[] = {"trade_id", "stockcode", "date", "time",
                           "volume_t", "price", "turnover_t"};
    istringstream header(line);
    for (int i = 0; i < 7; ++i) {
        if (!(header >> token) || token != names[i])
            throw runtime_error("unexpected header in trades.txt");
    }
    if (header >> extra) throw runtime_error("unexpected header field");

    int count = 0;
    while (getline(in, line)) {
        if (!IsBlank(line)) {
            if (count == INT_MAX) throw runtime_error("too many records");
            ++count;
        }
    }
    if (count == 0) throw runtime_error("no trade records");
    if (count > MAXSIZE) throw runtime_error("trade records exceed MAXSIZE");
    if (!InitList_Sq(list))
        throw runtime_error("cannot initialize trade list");
    // 临时数组只用于文件解析，构建完成后立即释放。
    trades *records = new trades[count];
    try {
        in.clear();
        in.seekg(0);
        getline(in, line);  // 跳过表头
        int lineNumber = 1;
        int loaded = 0;
        while (getline(in, line)) {
            ++lineNumber;
            if (IsBlank(line)) continue;
            trades record;
            istringstream row(line);
            if (!(row >> record.trade_id >> record.stockcode >> record.date
                      >> record.time >> record.volume_t >> record.price
                      >> record.turnover_t) || (row >> extra)) {
                ostringstream message;
                message << "invalid trade at line " << lineNumber;
                throw runtime_error(message.str());
            }
            // 先提升乘数类型，避免两个 int 的中间乘积溢出。
            long long expected = (long long)(record.volume_t) * record.price;
            if (record.trade_id <= 0 || record.date.size() != 8 ||
                record.time < 0 || record.time >= 86400000000000LL ||
                record.volume_t <= 0 || record.price <= 0 ||
                record.turnover_t != expected)
                throw runtime_error("invalid trade field value");
            if (loaded >= count) throw runtime_error("data file changed while reading");
            records[loaded] = record;
            ++loaded;
        }
        if (loaded != count) throw runtime_error("data file changed while reading");
        // 将解析好的记录数组交给顺序表构建函数，正式运行会执行 TODO 2B。
        if (!CreateList_Sq(list, records, count))
            throw runtime_error("cannot build trade list");
    } catch (...) {
        delete [] records;
        throw;
    }
    delete [] records;
}

// 按目标记录的位置截取，目标之后即使时间相同也不纳入统计。
bool BuildPrefix(const SqList &all, int tradeId, SqList &prefix)
{
    int position = LocateTrade_Sq(all, tradeId);  // 返回从 1 开始的逻辑位序
    if (position == 0) return false;
    const trades &target = all.elem[position - 1];
    if (!InitList_Sq(prefix))
        throw runtime_error("cannot initialize prefix list");
    for (int i = 0; i < position; ++i) {
        if (all.elem[i].stockcode == target.stockcode &&
            all.elem[i].date == target.date) {
            if (!ListInsert_Sq(prefix, prefix.length + 1, all.elem[i]))
                throw runtime_error("cannot append prefix record");
        }
    }
    return true;
}

// 只把成交量与成交额提取为连续数组，供 CPU 与 NPU 共用。
void ExtractNumeric(const SqList &prefix, NumericInput &input)
{
    // 两个数组的相同下标对应同一笔成交，不传送股票代码和日期字符串。
    input.length = prefix.length;
    input.volume = new long long[input.length];
    input.turnover = new long long[input.length];
    for (int i = 0; i < input.length; ++i) {
        input.volume[i] = prefix.elem[i].volume_t;
        input.turnover[i] = prefix.elem[i].turnover_t;
    }
}

void DestroyNumeric(NumericInput &input)
{
    delete [] input.volume;
    delete [] input.turnover;
    input.volume = 0;
    input.turnover = 0;
    input.length = 0;
}

// CPU 逐项求和，为检查 NPU 计算结果提供独立参照。
SumResult SumCpu(const NumericInput &input)
{
    SumResult sum = {0, 0};  // 两项累计值均为 long long

    for (int i = 0; i < input.length; ++i) {
        sum.volume += input.volume[i];
        sum.turnover += input.turnover[i];
    }
    return sum;
}

double CalcVwap(const SumResult &sum)
{
    if (sum.volume <= 0) throw runtime_error("invalid total volume");
    // 成交额按 0.0001 美元存储，计算结果换算为美元/股。
    return ((double)(sum.turnover) / sum.volume) / 10000.0;
}

// 根据累计成交量和成交额，从卖方视角评价目标成交价。
string EvaluateTrade(const trades &target, const SumResult &sum)
{
    double price = target.price / 10000.0;  // 目标成交价：美元/股
    double vwap = 0;
    if (sum.volume <= 0)
        throw runtime_error("invalid total volume");
    double turnover = sum.turnover / 10000.0;  // 累计成交额：美元
    long long volume = sum.volume;            // 累计成交量：股

    // TODO 5A：计算 VWAP，并根据卖方评价规则返回结果。
    vwap = turnover / volume;
    (void)price;
    (void)vwap;

    // 原始成交价乘以累计股数后，与原始单位的累计成交额直接比较。
    // 若乘积超过 long long 的边界，可直接确定比较结果。
    if (target.price > LLONG_MAX / volume)
        return "投资成功";
    if (target.price < LLONG_MIN / volume)
        return "投资失败";

    long long priceAmount = static_cast<long long>(target.price) * volume;
    if (priceAmount > sum.turnover)
    {
        return "投资成功";
    }
    return "投资失败";//相等也判失败
    // END TODO 5A
        
}

// CPU 参考分块规则，用于核对 NPU 各核实际处理的区间。
void GetRange(int n, int cores, int core, int &begin, int &end)
{
    int base = n / cores;
    int extra = n % cores;
    // 当前核之前共有 precedingExtra 条额外记录。
    int precedingExtra = extra;
    if (core < extra)
        precedingExtra = core;
    begin = core * base + precedingExtra;
    end = begin + base;
    if (core < extra)
        ++end;
}

// 使用单调时钟取得微秒时间，供平均耗时统计使用。
double NowUs()
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0)
        throw runtime_error("clock_gettime failed");
    return (double)(t.tv_sec) * 1000000.0 + t.tv_nsec / 1000.0;
}

// 默认第一阶段使用 32 个计算核，第二阶段固定使用一个核。
Options::Options() : dataPath("trades.txt"), tradeId(0), cores(32), device(0),
                     warmup(2), repeat(10), hasTradeId(false), diagnostic(false) {}

// 以下为命令行解析辅助代码，不属于学生需要补全的算法。
static int ParseInt(const string &text)
{
    istringstream in(text);
    int value;
    char extra;
    if (!(in >> value) || (in >> extra)) throw runtime_error("invalid integer argument");
    return value;
}

Options ParseArgs(int argc, char **argv)
{
    Options opt;
    for (int i = 1; i < argc; ++i) {
        string name(argv[i]);
        if (name == "--diagnostic") { opt.diagnostic = true; continue; }
        if (i + 1 >= argc) throw runtime_error("missing argument value: " + name);
        string value(argv[++i]);
        if (name == "--data") opt.dataPath = value;
        else if (name == "--csv") opt.csvPath = value;
        else if (name == "--trade-id") { opt.tradeId = ParseInt(value); opt.hasTradeId = true; }
        else if (name == "--cores") opt.cores = ParseInt(value);
        else if (name == "--device") opt.device = ParseInt(value);
        else if (name == "--warmup") opt.warmup = ParseInt(value);
        else if (name == "--repeat") opt.repeat = ParseInt(value);
        else throw runtime_error("unknown argument: " + name);
    }
    if (opt.cores < 1 || opt.cores > MAX_CORE_NUM || opt.device < 0 ||
        opt.warmup < 0 || opt.repeat < 1)
        throw runtime_error("invalid cores, device, warmup or repeat");
    // 未使用命令行指定编号时，从标准输入读取，不额外输出提示。
    if (!opt.hasTradeId && !(cin >> opt.tradeId))
        throw runtime_error("please input a trade_id");
    return opt;
}

void WriteMetrics(const string &path, const char *implementation,
                  const Options &opt, int n, int cores, int activeCores,
                  const SumResult &sum, const string &decision,
                  double avgUs, bool pass)
{
    if (path.empty()) return;
    ofstream out(path.c_str());
    if (!out) throw runtime_error("cannot write result CSV: " + path);
    // CSV 保存实验记录；业务程序的标准输出仍只有评价标签。
    string status;
    if (pass)
        status = "PASS";
    else
        status = "FAIL";
    out << "implementation,trade_id,n,cores,active_cores,volume_sum,turnover_sum,vwap,decision,avg_us,status\n";
    out << implementation << ',' << opt.tradeId << ',' << n << ',' << cores << ','
        << activeCores << ',' << sum.volume << ',' << sum.turnover << ','
        << fixed << setprecision(8) << CalcVwap(sum) << ',' << decision << ','
        << setprecision(3) << avgUs << ',' << status << '\n';
}
