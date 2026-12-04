#ifndef STOCK_TRADE_UTILS_HPP
#define STOCK_TRADE_UTILS_HPP
#include "bi_tree.hpp"
#include <string>
#include <vector>
using namespace std;

// 读取并校验交易文件的表头和字段，将记录保存到输入数组中。
void LoadTrades(const string &path, vector<trades> &all);
// 按文件顺序筛选同一股票当日记录，并确定目标位置。
bool SelectDay(const vector<trades> &all, int tradeId,
               vector<trades> &A, int &targetPosition);
// 通过线性累加生成独立的参考前缀和，并保留补零位置。
void ScanPrefixes(const vector<trades> &A, vector<PrefixValue> &result);
vector<PrefixValue> ReferencePrefixes(const vector<trades> &A, int leaves);
// 用独立参考值检查 CPU 树中所有结点的子树和与前缀结果。
void CheckCpuTree(const vector<PrefixValue> &reference, int leaves);
// 将累计成交额换算为美元，再除以累计成交量得到 VWAP。
double CalcVwap(const PrefixValue &sum);
// 计算累计 VWAP，并从卖方视角比较成交价、返回交易评价。
string EvaluateTrade(const trades &target, const PrefixValue &sum);
// 读取单调时钟并换算为微秒，用于统计算法执行时间。
double NowUs();

// 以下参数、计时和文件输出是辅助功能。
struct Options {
    string dataPath, csvPath;
    int tradeId, cores, device, warmup, repeat;
    bool hasTradeId, diagnostic;
    // 设置数据文件、核数、设备编号及计时参数的默认值。
    Options();
};
// 解析命令行选项，并检查交易编号、核数和计时参数的有效性。
Options ParseArgs(int argc, char **argv);
// 将交易评价、累计结果和平均耗时写入本次运行的 CSV 文件。
void WriteMetrics(const string &path, const char *implementation,
                  const Options &opt, int n, int leaves, int targetPosition,
                  int activeCores, const PrefixValue &sum, double avgUs,
                  const string &decision, bool pass);
#endif
