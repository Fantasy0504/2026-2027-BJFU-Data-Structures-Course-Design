#ifndef STOCK_TRADE_UTILS_HPP
#define STOCK_TRADE_UTILS_HPP
#include "seq_list.hpp"
#include <string>
using namespace std;

// 数据处理接口：读取、筛选累计范围和提取数值数组。
void LoadTrades(const string &path, SqList &list);
bool BuildPrefix(const SqList &all, int tradeId, SqList &prefix);
void ExtractNumeric(const SqList &prefix, NumericInput &input);
void DestroyNumeric(NumericInput &input);
// CPU 求和作为参照；评价函数可直接使用 NPU 返回的 SumResult。
SumResult SumCpu(const NumericInput &input);
double CalcVwap(const SumResult &sum);
string EvaluateTrade(const trades &target, const SumResult &sum);
void GetRange(int n, int cores, int core, int &begin, int &end);
double NowUs();

// 命令行参数集中保存在此结构中；下方解析代码作为辅助代码提供。
struct Options {
    string dataPath;
    string csvPath;
    int tradeId;
    int cores;
    int device;
    int warmup;
    int repeat;
    bool hasTradeId;
    bool diagnostic;
    Options();
};

// 运行参数、CPU 计时和结果文件输出接口。
Options ParseArgs(int argc, char **argv);
double BenchmarkCpu(const NumericInput &input, int warmup, int repeat,
                    SumResult &result);
void WriteMetrics(const string &path, const char *implementation,
                  const Options &opt, int n, int cores, int activeCores,
                  const SumResult &sum, const string &decision,
                  double avgUs, bool pass);
#endif
