// 第 15 关：基于顺序表的并行股票交易评估
// 代码来自华为 Notebook（02.04_extra_stock_trading_evaluation_seq.ipynb）的 trades.hpp、seq_list.hpp、
// seq_list.cpp、trade_utils.cpp 和 stock_vwap_npu.asc，合成一个文件在本地运行。
// 本地没有昇腾 NPU：两个核函数 stock_partial_sum、stock_merge_sum 保留原来的写法（TODO 部分与 Notebook 一致），
// 由 CPU 按核编号依次调用来模拟 32 个 Vector 核；真实 NPU 结果以华为平台实测为准。
#include <bits/stdc++.h>
using namespace std;

/*================ trades.hpp ================*/

// 一条记录对应一笔成交，价格和成交额均保存为放大后的整数。
typedef struct trades {
    int trade_id;          // 交易编号
    string stockcode;      // 股票代码
    string date;           // 交易日期
    long long time;        // 交易时间：当天零点起的纳秒数
    int volume_t;          // 成交量：股
    int price;             // 成交价：0.0001 美元/股
    long long turnover_t;  // 成交额：0.0001 美元
} trades;

typedef struct {

    // TODO 1A：定义存储空间基地址 elem 和当前表长 length 两个成员。
    trades *elem;//顺序表的数据空间
    int length;//当前记录数
    // END TODO 1A
} SqList;

// NPU 输入只保留计算需要的两列整数，两个数组下标一一对应。
typedef struct {
    long long *volume;     // 提取的成交量，提升为 64 位整数
    long long *turnover;   // 提取的成交额
    int length;
} NumericInput;

// CPU 与 NPU 使用相同的两项求和结果。
typedef struct {
    long long volume;      // 成交量合计
    long long turnover;    // 成交额合计
} SumResult;

// 每核写入四个 64 位整数，共 32 字节。
// 前两项为局部合计，后两项为区间起点与终点，供正确性检查使用。
enum { PARTIAL_STRIDE = 4, MAX_CORE_NUM = 32 };

/*================ seq_list.hpp / seq_list.cpp ================*/

const int MAXSIZE = 3000000;  // 顺序表的最大容量

// 初始化时申请连续存储空间，当前有效元素数从 0 开始。
bool InitList_Sq(SqList &L)
{
    if (L.elem != 0) return false;

    // TODO 2A：申请 MAXSIZE 条成交记录的空间，并将表长置为 0。
    L.elem = new trades[MAXSIZE];//申请顺序表空间
    L.length = 0;
    // END TODO 2A

    return true;
}

bool CreateList_Sq(SqList &L, const trades records[], int n)
{
    // 构建操作以已初始化的空表为起点，容量与参数检查已经给出。
    if (L.elem == 0 || L.length != 0 || n < 0 || n > MAXSIZE) return false;
    if (n > 0 && records == 0) return false;

    // TODO 2B：用一个 for 循环依次存入各条成交记录，并更新表长。
    for (int i = 0;i < n;i++)
    {
        L.elem[i] = records[i];//按原顺序复制
        L.length++;
    }
    // END TODO 2B

    return true;
}

// new[] 对应 delete[]，释放后重置指针与表长。
void DestroyList_Sq(SqList &L)
{
    delete [] L.elem;
    L.elem = 0;
    L.length = 0;
}

bool ListInsert_Sq(SqList &L, int i, trades e)
{
    if (i < 1 || i > L.length + 1) return false;
    if (L.length >= MAXSIZE) return false;
    // 辅助插入操作已经提供；第 i 个位置对应数组下标 i-1。
    // 从后向前移动元素，避免覆盖尚未移动的记录。
    for (int j = L.length - 1; j >= i - 1; j--)
        L.elem[j + 1] = L.elem[j];
    L.elem[i - 1] = e;
    ++L.length;
    return true;
}

// 顺序查找：找到时返回逻辑位序，未找到返回 0。
int LocateTrade_Sq(const SqList &L, int tradeId)
{
    for (int i = 0; i < L.length; ++i)
        if (L.elem[i].trade_id == tradeId) return i + 1;
    return 0;
}

/*================ trade_utils.cpp ================*/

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

    // 先判断交叉乘积是否超出 long long，再用原始整数单位进行比较。
    bool success = target.price > LLONG_MAX / volume;
    if (!success && target.price >= LLONG_MIN / volume)
    {
        long long priceAmount = static_cast<long long>(target.price) * volume;
        success = priceAmount > sum.turnover;
    }
    if (success)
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

/*================ stock_vwap_npu.asc（在 CPU 上模拟） ================*/

// 本地模拟用：GlobalTensor 只保留按下标读取 GetValue，其余接口在真实 NPU 上由 Ascend C 提供。
struct GlobalTensor {
    const int64_t *data;
    int64_t GetValue(uint32_t i) const { return data[i]; }
};

// 真实核函数由 <<<cores, 0, stream>>> 同时启动在多个 Vector 核上；这里多传入当前核编号 core 和核数 cores。
void stock_partial_sum(const int64_t *volume, const int64_t *turnover, int64_t *partial, uint32_t n,
    uint32_t core, uint32_t cores)
{
    // TODO 3A：计算每核至少处理的记录数和剩余记录数。
    uint32_t base = n / cores;//每个核至少处理的记录数
    uint32_t extra = n % cores;//还要分出去的记录数
    // END TODO 3A


    // 前 extra 个核各多处理一条记录，使各核记录数最多相差一条。
    // precedingExtra 表示排在当前核之前的额外记录数。
    uint32_t precedingExtra = extra;
    if (core < extra)
        precedingExtra = core;
    uint32_t begin = core * base + precedingExtra;
    uint32_t end = begin + base;
    if (core < extra)
        ++end;

    // GlobalTensor 将传入的 Device 地址包装为可按下标访问的数组。
    GlobalTensor volumeGm = {volume}, turnoverGm = {turnover};

    // 核之间并行；每个核只在自己的 [begin, end) 区间内顺序累加。
    int64_t volumeSum = 0;
    int64_t turnoverSum = 0;

    // TODO 4A：遍历当前核的区间，分别累加成交量和成交额。
    for (uint32_t i = begin;i < end;i++)
    {
        volumeSum += volumeGm.GetValue(i);
        turnoverSum += turnoverGm.GetValue(i);
    }
    // END TODO 4A

    // 偏移 core*4，保证各核写入互不重叠的 32 字节结果槽。
    partial[core * 4] = volumeSum;
    partial[core * 4 + 1] = turnoverSum;
    // 后两项记录区间边界，只用于检查，不计入最终两项总和。
    partial[core * 4 + 2] = (int64_t)(begin);
    partial[core * 4 + 3] = (int64_t)(end);
}

void stock_merge_sum(const int64_t *partial, int64_t *result, uint32_t cores)
{
    int64_t volumeSum = 0;
    int64_t turnoverSum = 0;
    // 每个结果槽只累加前两项；区间边界不参与求和。
    for (uint32_t core = 0; core < cores; ++core) {
        volumeSum += partial[core * 4];
        turnoverSum += partial[core * 4 + 1];
    }
    result[0] = volumeSum;
    result[1] = turnoverSum;
}

/*================ 主函数：网页演示用 ================*/

int main()
{
    SqList all = {0, 0}, prefix = {0, 0};
    NumericInput input = {0, 0, 0};
    ofstream fout("result.txt");
    if (!fout.is_open()) return 1;
    int exitCode = 0;
    try {
        // ---------- 1. 从 input.txt 读取交易编号 ----------
        ifstream fin("input.txt");
        int tradeId = 0;
        if (!(fin >> tradeId)) throw runtime_error("please input a trade_id");
        // ---------- 2. 读取 trades.txt，构建顺序表 ----------
        LoadTrades("trades.txt", all);
        fout << "顺序表记录数: " << all.length << '\n';
        // ---------- 3. 顺序查找目标成交，截取同一股票同一交易日的累计范围 ----------
        int position = LocateTrade_Sq(all, tradeId);
        if (!BuildPrefix(all, tradeId, prefix)) {
            fout << "查找失败\n";
        } else {
            const trades &target = prefix.elem[prefix.length - 1];
            fout << "交易编号: " << target.trade_id << '\n'
                 << "目标位置: " << position << '\n'
                 << "股票代码: " << target.stockcode << '\n'
                 << "交易日期: " << target.date << '\n'
                 << "成交价: " << fixed << setprecision(4) << target.price / 10000.0 << '\n'
                 << "累计记录数: " << prefix.length << '\n';
            ExtractNumeric(prefix, input);
            // ---------- 4. 两阶段求和：第一阶段 32 个核各算一段，第二阶段 1 个核汇总 ----------
            uint32_t cores = 32;
            int64_t partial[MAX_CORE_NUM * PARTIAL_STRIDE] = {0};
            int64_t result[PARTIAL_STRIDE] = {0};
            for (uint32_t core = 0;core < cores;core++)
            {
                stock_partial_sum((const int64_t *)input.volume, (const int64_t *)input.turnover, partial, (uint32_t)input.length, core, cores);
            }
            stock_merge_sum(partial, result, cores);
            fout << "计算核数: " << cores << '\n';
            for (uint32_t core = 0;core < cores;core++)
            {
                fout << "CORE " << core << " [" << partial[core * 4 + 2] << "," << partial[core * 4 + 3] << ") volume="
                     << partial[core * 4] << " turnover=" << partial[core * 4 + 1] << '\n';
            }
            // ---------- 5. 和 CPU 逐项求和核对，再计算 VWAP 并评价 ----------
            SumResult sum = {result[0], result[1]};
            SumResult reference = SumCpu(input);
            bool pass = sum.volume == reference.volume && sum.turnover == reference.turnover;
            volatile long long sink = 0;//每次求和的结果都用上，避免编译器把重复计时的循环优化掉
            auto start = chrono::steady_clock::now();
            for (int r = 0;r < 10;r++) sink = sink + SumCpu(input).volume;
            double cpuUs = chrono::duration<double, micro>(chrono::steady_clock::now() - start).count() / 10;
            fout << "成交量合计: " << sum.volume << '\n'
                 << "成交额合计: " << sum.turnover << '\n'
                 << "校验: " << (pass ? "PASS" : "FAIL") << '\n'
                 << "VWAP: " << fixed << setprecision(8) << CalcVwap(sum) << '\n'
                 << "CPU 求和平均耗时(us): " << setprecision(3) << cpuUs << '\n'
                 << "评价: " << EvaluateTrade(target, sum) << '\n';
        }
    } catch (const exception &error) {
        fout << "[ERROR] " << error.what() << '\n';
        exitCode = 1;
    }
    fout.close();
    DestroyNumeric(input); DestroyList_Sq(prefix); DestroyList_Sq(all);
    return exitCode;
}
