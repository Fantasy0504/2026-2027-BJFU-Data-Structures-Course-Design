#include "trade_utils.hpp"
#include <iostream>
#include <stdexcept>
using namespace std;

// 读取并筛选成交记录，在 CPU 上计算前缀和、检查结果并完成交易评价。
int main(int argc, char **argv)
{
    try {
        Options opt = ParseArgs(argc, argv);
        vector<trades> all, A;
        int targetPosition = -1;
        const double readStart = NowUs();
        LoadTrades(opt.dataPath, all);
        const double filterStart = NowUs();
        const bool found = SelectDay(all, opt.tradeId, A, targetPosition);
        const double filterUs = NowUs() - filterStart;
        if (opt.diagnostic)
            cerr << "[PHASES_US] read=" << filterStart - readStart
                 << " filter=" << filterUs << '\n';
        if (!found) {
            cout << "查找失败\n";
            return 0;
        }
        int leaves = PaddedLeafCount((int)A.size());
        CreateBiTree(A, leaves);
        double totalUs = 0;
        for (int round = -opt.warmup; round < opt.repeat; round++) {
            ResetTreeValues(A, leaves);  // 恢复输入不计时
            double start = NowUs();
            ForwardCpu(leaves);
            BackwardCpu(leaves);
            double elapsed = NowUs() - start;
            if (round >= 0)
                totalUs += elapsed;
        }
        vector<PrefixValue> reference(leaves);
        double serialUs = 0;
        for (int round = -opt.warmup; round < opt.repeat; ++round) {
            const double start = NowUs();
            ScanPrefixes(A, reference);
            if (round >= 0)
                serialUs += NowUs() - start;
        }
        CheckCpuTree(reference, leaves);
        // 目标成交编号对应叶子结点，累计值直接取自 C 数组。
        int position = leaves - 1 + targetPosition;
        PrefixValue sum = CpuPrefixValue(position);
        string decision = EvaluateTrade(A[targetPosition], sum);
        WriteMetrics(opt.csvPath, "cpu_tree", opt, (int)A.size(), leaves,
                     targetPosition, 1, sum, totalUs / opt.repeat, decision, true);
        if (opt.diagnostic) {
            cerr << "[CPU_SERIAL_US] avg=" << serialUs / opt.repeat << '\n';
            cerr << "[CPU ARRAY TREE] n=" << A.size() << " leaves=" << leaves
                 << " nodes=" << 2 * leaves - 1 << " target_position=" << targetPosition
                 << " ALL B/C VALUES PASS\n";
        }
        cout << decision << '\n';
        return 0;
    } catch (const exception &error) {
        cerr << "[ERROR] " << error.what() << '\n';
        return 1;
    }
}
