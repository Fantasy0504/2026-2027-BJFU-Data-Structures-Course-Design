#include "trade_utils.hpp"
#include <iostream>
#include <stdexcept>
using namespace std;

// 检查给定条件，条件不成立时抛出带有说明的异常。
static void Check(bool condition, const char *message)
{
    if (!condition)
        throw runtime_error(message);
}

// 生成一条用于功能检查的成交记录，并计算其成交额。
static trades MakeTrade(int id, int volume, int price)
{
    trades t;
    t.trade_id = id;
    t.stockcode = "AAPL";
    t.date = "20191230";
    t.time = 34200000000000LL;
    t.volume_t = volume;
    t.price = price;
    t.turnover_t = (long long)volume * price;
    return t;
}

// 针对指定输入规模，检查建树、补零、两次遍历及重复运行结果。
static void CheckCase(int n)
{
    vector<trades> A;
    for (int i = 0; i < n; i++)
        A.push_back(MakeTrade(i + 1, i + 9, 10000 + 100 * (i % 5)));
    int leaves = PaddedLeafCount(n);
    CreateBiTree(A, leaves);
    int nodes = 2 * leaves - 1;
    Check(nodes <= MAXTSIZE, "tree capacity check failed");
    for (int i = 0; i < leaves; i++) {
        int position = leaves - 1 + i;
        if (i < n) {
            Check(B[position].trade_id == A[i].trade_id,
                  "leaf record order check failed");
            Check(B[position].stockcode == A[i].stockcode &&
                  B[position].date == A[i].date &&
                  B[position].time == A[i].time &&
                  B[position].price == A[i].price,
                  "leaf record fields check failed");
        } else {
            Check(B[position].volume_t == 0 && B[position].turnover_t == 0,
                  "padding should be zero");
        }
    }
    // 重复计算也应得到相同结果，避免依赖上一轮的累计值。
    for (int round = 0; round < 2; round++) {
        ResetTreeValues(A, leaves);
        ForwardCpu(leaves);
        BackwardCpu(leaves);
        CheckCpuTree(ReferencePrefixes(A, leaves), leaves);
    }
    if (n == 8) {
        int expected[8] = {9, 19, 30, 42, 55, 69, 84, 100};
        for (int i = 0; i < 8; i++)
            Check(C[leaves - 1 + i].volume_t == expected[i], "8-value example failed");
    }
    if (n == 65)
        Check(leaves == 128 && nodes == 255, "65 inputs must pad to 128 leaves");
}

// 运行不同输入规模和评价边界的功能检查，并报告检查结果。
int main()
{
    try {
        int sizes[9] = {1, 2, 3, 8, 27, 65, 127, 129, 4097};
        for (int i = 0; i < 9; i++)
            CheckCase(sizes[i]);
        bool rejected = false;
        try { PaddedLeafCount(131073); }
        catch (const runtime_error &) { rejected = true; }
        Check(rejected, "tree capacity should be checked before building");
        // 同时检查稳定排序、目标位置和卖方评价规则。
        vector<trades> all, selected;
        all.push_back(MakeTrade(101, 100, 10000));
        all.push_back(MakeTrade(102, 100, 20000));
        all.push_back(MakeTrade(103, 100, 10000));
        int target = -1;
        Check(SelectDay(all, 102, selected, target) && target == 1,
              "equal-time order check failed");
        int leaves = PaddedLeafCount((int)selected.size());
        CreateBiTree(selected, leaves);
        ForwardCpu(leaves);
        BackwardCpu(leaves);
        vector<PrefixValue> prefix = CollectPrefixes(leaves);
        Check(EvaluateTrade(selected[0], prefix[0]) == "投资失败", "equal price check failed");
        Check(EvaluateTrade(selected[1], prefix[1]) == "投资成功", "higher price check failed");
        Check(EvaluateTrade(selected[2], prefix[2]) == "投资失败", "lower price check failed");
        Check(!SelectDay(all, -1, selected, target), "missing trade check failed");
        cout << "ARRAY TREE CPU CHECKS PASS\n";
        return 0;
    } catch (const exception &error) {
        cerr << "[TEST ERROR] " << error.what() << '\n';
        return 1;
    }
}
