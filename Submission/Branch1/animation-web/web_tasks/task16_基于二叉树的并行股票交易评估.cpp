// 第 16 关（选做）：基于二叉树的并行股票交易评估
// 网页演示用：把华为实验 02.05 Notebook 里的 trades.hpp、bi_tree.cpp、trade_utils.cpp、cpu_main.cpp 合成一个文件；
// Ascend C 的 tree_forward / tree_backward 两个核函数在 CPU 上按核号逐个模拟（每个核处理本层连续的一段结点），算法和分块方式与 NPU 版一致。
// 输入 input.txt：第一行交易编号；第二行可选，计算核数（1、2、4、8、16、32，默认 32）。输出 result.txt。
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;

// ==================== trades.hpp ====================
typedef struct trades {
    int trade_id;          // 交易编号
    string stockcode;      // 股票代码
    string date;           // 交易日期
    long long time;        // 当天零点起累计的纳秒数
    int volume_t;          // 成交量，单位为股
    int price;             // 成交价，单位为 0.0001 美元/股
    long long turnover_t;  // 成交额，单位为 0.0001 美元
} trades;

#define MAX_RECORDS 3000000
#define MAXTSIZE 300000
#define MAX_CORE_NUM 32

// TODO 1A
typedef trades SqBiTree[MAXTSIZE];

struct PrefixValue {
    int volume_t;
    long long turnover_t;
};

// ==================== bi_tree.cpp ====================
// TODO 1B
SqBiTree B;
SqBiTree C;

int PaddedLeafCount(int recordCount)
{
    if (recordCount <= 0)
        throw runtime_error("record count must be positive");
    int leaves = 1;
    while (leaves < recordCount) {
        if (leaves > MAXTSIZE / 2)
            throw runtime_error("tree exceeds MAXTSIZE");
        leaves *= 2;                                   // TODO 2A
    }
    if (2LL * leaves - 1 > MAXTSIZE)
        throw runtime_error("tree exceeds MAXTSIZE");
    return leaves;
}

int TreeHeight(int leaves)
{
    int height = 0;
    while (leaves > 1) {
        leaves = leaves / 2;
        height++;
    }
    return height;
}

int TreeIndex(int count, int j) { return count + j - 2; }

int ActiveCoreCount(int requested, int count) { return count < requested ? count : requested; }

void CreateBiTree(const vector<trades> &A, int leaves, int requested)
{
    if (leaves != PaddedLeafCount((int)A.size()))
        throw runtime_error("incorrect padded leaf count");
    int cores = ActiveCoreCount(requested, leaves);
    if (cores <= 0 || leaves % cores != 0)
        throw runtime_error("invalid initial partition");
    int blockSize = leaves / cores;
    int nodes = 2 * leaves - 1;
    for (int i = 0; i < nodes; i++) {
        B[i].trade_id = 0; B[i].stockcode = ""; B[i].date = ""; B[i].time = 0;
        B[i].volume_t = 0; B[i].price = 0; B[i].turnover_t = 0;
        C[i] = B[i];
    }
    for (int core = 0; core < cores; core++) {
        int begin = core * blockSize, end = (core + 1) * blockSize;
        for (int i = begin; i < end; i++) {
            if (i < (int)A.size()) {
                int position = leaves - 1 + i;         // TODO 2B
                B[position] = A[i];
                C[position] = A[i];
                C[position].volume_t = 0;
                C[position].turnover_t = 0;
            }
        }
    }
}

void ResetTreeValues(const vector<trades> &A, int leaves)
{
    int nodes = 2 * leaves - 1;
    for (int i = 0; i < nodes; i++) {
        B[i].volume_t = 0; B[i].turnover_t = 0;
        C[i].volume_t = 0; C[i].turnover_t = 0;
    }
    for (int i = 0; i < (int)A.size(); i++) {
        int position = leaves - 1 + i;
        B[position].volume_t = A[i].volume_t;
        B[position].turnover_t = A[i].turnover_t;
    }
}

// ==================== stock_vwap_npu.asc 的两个核函数，在 CPU 上按核号模拟 ====================
// 一次启动只处理树的一层；core 是从 0 开始的核编号，cores 是本次启动的核数。
void tree_forward(uint32_t core, uint32_t cores, uint32_t count)
{
    uint32_t blockSize = count / cores;                // TODO 3A
    uint32_t begin = core * blockSize + 1;
    uint32_t end = begin + blockSize - 1;
    for (uint32_t j = begin; j <= end; j++) {
        uint32_t current = TreeIndex(count, j);
        uint32_t left = TreeIndex(2 * count, 2 * j - 1);
        uint32_t right = TreeIndex(2 * count, 2 * j);
        B[current].volume_t = B[left].volume_t + B[right].volume_t;          // TODO 4A
        B[current].turnover_t = B[left].turnover_t + B[right].turnover_t;
    }
}

void tree_backward(uint32_t core, uint32_t cores, uint32_t count)
{
    uint32_t blockSize = count / cores;
    uint32_t begin = core * blockSize + 1;
    uint32_t end = (core + 1) * blockSize;
    for (uint32_t j = begin; j <= end; j++) {
        uint32_t current = TreeIndex(count, j);
        if (j == 1) {                                  // TODO 4B-1
            C[current].volume_t = B[current].volume_t;
            C[current].turnover_t = B[current].turnover_t;
        } else if (j % 2 == 0) {                       // TODO 4B-2
            uint32_t parent = TreeIndex(count / 2, j / 2);
            C[current].volume_t = C[parent].volume_t;
            C[current].turnover_t = C[parent].turnover_t;
        } else {                                       // TODO 4B-3
            uint32_t previous = TreeIndex(count / 2, (j - 1) / 2);
            C[current].volume_t = C[previous].volume_t + B[current].volume_t;
            C[current].turnover_t = C[previous].turnover_t + B[current].turnover_t;
        }
    }
}

// Host 侧：自下而上每层启动一次正向核函数，再自上而下每层启动一次反向核函数
struct Launch { int h; uint32_t count, cores; };

void LaunchForward(int leaves, int requested, vector<Launch> *log)
{
    int height = TreeHeight(leaves);
    uint32_t count = leaves;
    for (int h = 1; h <= height; h++) {
        count = count / 2;
        uint32_t cores = ActiveCoreCount(requested, count);
        for (uint32_t core = 0; core < cores; core++) tree_forward(core, cores, count);
        if (log) log->push_back({h, count, cores});
    }
}

void LaunchBackward(int leaves, int requested, vector<Launch> *log)
{
    int height = TreeHeight(leaves);
    uint32_t count = 1;
    for (int h = height; h >= 0; h--) {
        uint32_t cores = ActiveCoreCount(requested, count);
        for (uint32_t core = 0; core < cores; core++) tree_backward(core, cores, count);
        if (log) log->push_back({h, count, cores});
        count = count * 2;
    }
}

// ==================== trade_utils.cpp ====================
void LoadTrades(const string &path, vector<trades> &all)
{
    ifstream in(path.c_str());
    if (!in) throw runtime_error("cannot open data file: " + path);
    string line, token, extra;
    if (!getline(in, line)) throw runtime_error("empty data file");
    if (line.size() >= 3 && line.substr(0, 3) == "\xEF\xBB\xBF") line = line.substr(3);
    const char *fields[7] = {"trade_id", "stockcode", "date", "time", "volume_t", "price", "turnover_t"};
    istringstream header(line);
    for (int i = 0; i < 7; i++)
        if (!(header >> token) || token != fields[i]) throw runtime_error("unexpected header in trades.txt");
    all.clear();
    all.reserve(MAX_RECORDS);
    while (getline(in, line)) {
        if (line.find_first_not_of(" \t\r\n") == string::npos) continue;
        trades r;
        istringstream row(line);
        if (!(row >> r.trade_id >> r.stockcode >> r.date >> r.time >> r.volume_t >> r.price >> r.turnover_t))
            throw runtime_error("invalid data line");
        if ((int)all.size() >= MAX_RECORDS) throw runtime_error("file exceeds MAX_RECORDS");
        all.push_back(r);
    }
    if (all.empty()) throw runtime_error("no trade records");
}

static bool EarlierTrade(const trades &a, const trades &b) { return a.time < b.time; }

bool SelectDay(const vector<trades> &all, int tradeId, vector<trades> &A, int &targetPosition)
{
    int found = -1;
    for (int i = 0; i < (int)all.size(); i++)
        if (all[i].trade_id == tradeId) { found = i; break; }
    if (found == -1) return false;
    A.clear();
    for (int i = 0; i < (int)all.size(); i++)
        if (all[i].stockcode == all[found].stockcode && all[i].date == all[found].date) A.push_back(all[i]);
    stable_sort(A.begin(), A.end(), EarlierTrade);
    long long volume = 0, turnover = 0;
    targetPosition = -1;
    for (int i = 0; i < (int)A.size(); i++) {
        if (volume > INT_MAX - A[i].volume_t || turnover > LLONG_MAX - A[i].turnover_t)
            throw runtime_error("daily totals exceed the specified field types");
        volume += A[i].volume_t;
        turnover += A[i].turnover_t;
        if (A[i].trade_id == tradeId) targetPosition = i;
    }
    return targetPosition >= 0;
}

// 独立的线性累加，只用来检查树算出的 B、C
bool CheckTree(const vector<trades> &A, int leaves)
{
    vector<PrefixValue> ref(leaves);
    PrefixValue run = {0, 0};
    for (int i = 0; i < leaves; i++) {
        if (i < (int)A.size()) { run.volume_t += A[i].volume_t; run.turnover_t += A[i].turnover_t; }
        ref[i] = run;
    }
    int count = leaves, span = 1;
    while (count >= 1) {
        for (int j = 1; j <= count; j++) {
            int current = TreeIndex(count, j), first = (j - 1) * span, last = j * span - 1;
            PrefixValue sub = ref[last];
            if (first > 0) { sub.volume_t -= ref[first - 1].volume_t; sub.turnover_t -= ref[first - 1].turnover_t; }
            if (B[current].volume_t != sub.volume_t || B[current].turnover_t != sub.turnover_t ||
                C[current].volume_t != ref[last].volume_t || C[current].turnover_t != ref[last].turnover_t)
                return false;
        }
        count /= 2; span *= 2;
    }
    return true;
}

string EvaluateTrade(const trades &target, const PrefixValue &sum, double &vwap)
{
    if (sum.volume_t <= 0) throw runtime_error("invalid cumulative volume");
    double turnover = sum.turnover_t / 10000.0;
    int volume = sum.volume_t;
    vwap = turnover / volume;                          // TODO 5A
    long long priceAmount = static_cast<long long>(target.price) * volume;
    if (priceAmount > sum.turnover_t) return "投资成功";
    return "投资失败";
}

// ==================== 主函数 ====================
int main()
{
    ofstream fout("result.txt");
    try {
        ifstream fin("input.txt");
        int tradeId = 0, requested = MAX_CORE_NUM;
        if (!(fin >> tradeId)) { fout << "请输入交易编号\n"; return 0; }
        int c;
        if (fin >> c) requested = c;
        if (requested < 1 || requested > MAX_CORE_NUM || (requested & (requested - 1)))
            throw runtime_error("核数要是 1、2、4、8、16、32 之一");

        vector<trades> all, A;
        LoadTrades("trades.txt", all);
        fout << "交易文件记录数: " << all.size() << '\n';
        int targetPosition = -1;
        if (!SelectDay(all, tradeId, A, targetPosition)) { fout << "查找失败\n"; return 0; }

        int leaves = PaddedLeafCount((int)A.size()), height = TreeHeight(leaves);
        CreateBiTree(A, leaves, requested);
        vector<Launch> fwd, bwd;
        ResetTreeValues(A, leaves);
        LaunchForward(leaves, requested, &fwd);
        LaunchBackward(leaves, requested, &bwd);
        bool ok = CheckTree(A, leaves);

        // 计时：和 Notebook 的 CPU 版一样，预热 2 次、正式 10 次，只计正向和反向遍历
        double total = 0;
        for (int round = -2; round < 10; round++) {
            ResetTreeValues(A, leaves);
            auto t0 = chrono::steady_clock::now();
            LaunchForward(leaves, requested, nullptr);
            LaunchBackward(leaves, requested, nullptr);
            auto t1 = chrono::steady_clock::now();
            if (round >= 0) total += chrono::duration<double, micro>(t1 - t0).count();
        }

        const trades &target = A[targetPosition];
        int position = leaves - 1 + targetPosition;
        PrefixValue sum = {C[position].volume_t, C[position].turnover_t};
        double vwap = 0;
        string decision = EvaluateTrade(target, sum, vwap);

        fout << "交易编号: " << target.trade_id << '\n'
             << "股票代码: " << target.stockcode << '\n'
             << "交易日期: " << target.date << '\n'
             << "当日记录数: " << A.size() << '\n'
             << "目标位置: " << targetPosition + 1 << '\n'
             << "补齐叶子数: " << leaves << '\n'
             << "补零叶子数: " << leaves - (int)A.size() << '\n'
             << "树高: " << height << '\n'
             << "结点数: " << 2 * leaves - 1 << '\n'
             << "计算核数: " << requested << '\n';
        for (auto &l : fwd) fout << "FORWARD h=" << l.h << " count=" << l.count << " cores=" << l.cores << " block=" << l.count / l.cores << '\n';
        for (auto &l : bwd) fout << "BACKWARD h=" << l.h << " count=" << l.count << " cores=" << l.cores << " block=" << l.count / l.cores << '\n';
        fout << "根结点 B 成交量: " << B[0].volume_t << '\n'
             << "根结点 B 成交额: " << B[0].turnover_t << '\n';
        // 前 8 个叶子的成交量和对应的 C，用来在网页上演示一棵小树
        fout << "前 8 笔成交量:";
        for (int i = 0; i < 8 && i < leaves; i++) fout << ' ' << B[leaves - 1 + i].volume_t;
        fout << "\n前 8 笔累计成交量:";
        for (int i = 0; i < 8 && i < leaves; i++) fout << ' ' << C[leaves - 1 + i].volume_t;
        fout << '\n'
             << "累计成交量: " << sum.volume_t << '\n'
             << "累计成交额: " << sum.turnover_t << '\n'
             << "校验: " << (ok ? "B、C 全部与线性累加一致" : "不一致") << '\n'
             << fixed << setprecision(2) << "成交价: " << target.price / 10000.0 << '\n'
             << setprecision(8) << "VWAP: " << vwap << '\n'
             << setprecision(2) << "CPU 树计算平均耗时(us): " << total / 10 << '\n'
             << "评价: " << decision << '\n';
    } catch (const exception &error) {
        fout << "[ERROR] " << error.what() << '\n';
    }
    return 0;
}
