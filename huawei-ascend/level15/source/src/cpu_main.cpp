#include "trade_utils.hpp"
#include <iostream>
#include <exception>
using namespace std;

// 计时循环与 SumCpu 分处不同源文件，常规非 LTO 编译下逐次调用求和。
double BenchmarkCpu(const NumericInput &input, int warmup, int repeat, SumResult &result)
{
    // 预热不计时，正式重复运行后取平均值。
    for (int i = 0; i < warmup; ++i) result = SumCpu(input);
    double start = NowUs();
    for (int i = 0; i < repeat; ++i) result = SumCpu(input);
    return (NowUs() - start) / repeat;
}

// 按读取、筛选、数值提取、求和、评价的顺序执行，并在结束前释放空间。
int main(int argc, char **argv)
{
    SqList all = {0, 0};
    SqList prefix = {0, 0};
    NumericInput input = {0, 0, 0};
    int exitCode = 0;
    try {
        Options opt = ParseArgs(argc, argv);
        const double readStart = NowUs();
        LoadTrades(opt.dataPath, all);
        const double filterStart = NowUs();
        const bool found = BuildPrefix(all, opt.tradeId, prefix);
        const double filterUs = NowUs() - filterStart;
        if (opt.diagnostic)
            cerr << "[PHASES_US] read=" << filterStart - readStart
                 << " filter=" << filterUs << '\n';
        if (!found) {
            cout << "查找失败\n";
        } else {
            ExtractNumeric(prefix, input);
            SumResult sum = {0, 0};
            double avgUs = BenchmarkCpu(input, opt.warmup, opt.repeat, sum);
            string decision = EvaluateTrade(prefix.elem[prefix.length - 1], sum);
            WriteMetrics(opt.csvPath, "cpu", opt, input.length, 1, 1, sum,
                         decision, avgUs, true);
            if (opt.diagnostic)
                cerr << "[CPU] loaded=" << all.length << " prefix=" << input.length
                          << " volume=" << sum.volume << " turnover=" << sum.turnover << '\n';
            cout << decision << '\n';
        }
    } catch (const exception &error) {
        cerr << "[ERROR] " << error.what() << '\n';
        exitCode = 1;
    }
    DestroyNumeric(input);
    DestroyList_Sq(prefix);
    DestroyList_Sq(all);
    return exitCode;
}
