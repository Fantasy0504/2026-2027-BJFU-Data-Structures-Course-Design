#include "trade_utils.hpp"
#include <iostream>
#include <stdexcept>
using namespace std;

// 小规模人工样例用于检查基本操作和边界，不替代真实数据文件。
static void Check(bool condition, const char *message)
{
    if (!condition) throw runtime_error(message);
}

// 构造一条完整的人工成交记录，乘法前先转为 long long。
static trades MakeTrade(int id, const char *stock, const char *date, int volume, int price)
{
    trades t;
    t.trade_id = id; t.stockcode = stock; t.date = date;
    t.time = 34200000000000LL;
    t.volume_t = volume; t.price = price;
    t.turnover_t = (long long)(volume) * price;
    return t;
}

int main()
{
    SqList L = {0, 0}, all = {0, 0}, prefix = {0, 0};
    NumericInput input = {0, 0, 0};
    try {
        Check(sizeof(long long) == 8, "long long must be 64-bit");
        Check(InitList_Sq(L) && L.length == 0, "initialization failed");
        Check(ListInsert_Sq(L, 1, MakeTrade(1, "AAPL", "20191230", 1, 100)), "insert failed");
        Check(ListInsert_Sq(L, 2, MakeTrade(3, "AAPL", "20191230", 1, 100)), "append failed");
        Check(ListInsert_Sq(L, 2, MakeTrade(2, "AAPL", "20191230", 1, 100)), "middle insertion failed");
        Check(L.elem[0].trade_id == 1 && L.elem[1].trade_id == 2 && L.elem[2].trade_id == 3,
              "element movement failed");
        // 按值传递待插入元素，移动数组时仍能正确插入表内某元素的副本。
        Check(ListInsert_Sq(L, 1, L.elem[2]) && L.elem[0].trade_id == 3 &&
              L.elem[2].trade_id == 2, "insertion of an existing element failed");
        Check(!ListInsert_Sq(L, 0, L.elem[0]), "invalid position accepted");
        Check(LocateTrade_Sq(L, 2) == 3 && LocateTrade_Sq(L, 999) == 0, "lookup failed");

        // 顺序表存满 MAXSIZE 条记录后，应拒绝继续插入。
        while (L.length < MAXSIZE)
            Check(ListInsert_Sq(L, L.length + 1, L.elem[0]), "fill list failed");
        Check(!ListInsert_Sq(L, MAXSIZE + 1, L.elem[0]) &&
              L.length == MAXSIZE, "capacity check failed");

        // 同一时间的成交仍按记录位置确定累计边界。
        Check(InitList_Sq(all), "initialization failed");
        trades samples[5];
        samples[0] = MakeTrade(1, "AAPL", "20191230", 2, 1000000);
        samples[1] = MakeTrade(2, "MSFT", "20191230", 3, 2000000);
        samples[2] = MakeTrade(3, "AAPL", "20191231", 9, 9000000);
        samples[3] = MakeTrade(4, "AAPL", "20191230", 1, 1200000);
        samples[4] = MakeTrade(5, "AAPL", "20191230", 7, 8000000);
        Check(CreateList_Sq(all, samples, 5), "build list failed");
        Check(BuildPrefix(all, 4, prefix), "prefix not found");
        Check(prefix.length == 2 && prefix.elem[1].trade_id == 4, "scope or tie boundary failed");
        ExtractNumeric(prefix, input);
        SumResult sum = SumCpu(input);
        Check(sum.volume == 3 && sum.turnover == 3200000, "CPU sum failed");
        Check(EvaluateTrade(prefix.elem[1], sum) == "投资成功", "seller evaluation failed");
        SumResult first = {2, 2000000};
        Check(EvaluateTrade(all.elem[0], first) == "投资失败", "equality rule failed");

        // 包含 n<cores、不能整除以及空区间等情形。
        for (int n = 1; n <= 35; ++n) {
            for (int cores = 1; cores <= MAX_CORE_NUM; ++cores) {
                int previousEnd = 0, total = 0;
                for (int c = 0; c < cores; ++c) {
                    int begin, end;
                    GetRange(n, cores, c, begin, end);
                    Check(begin == previousEnd && begin <= end && end <= n, "partition failed");
                    total += end - begin;
                    previousEnd = end;
                }
                Check(total == n && previousEnd == n, "coverage failed");
            }
        }
        cout << "CPU list / scope / sum / partition checks: PASS\n";
    } catch (const exception &e) {
        DestroyNumeric(input);
        DestroyList_Sq(prefix); DestroyList_Sq(all); DestroyList_Sq(L);
        cerr << e.what() << '\n';
        return 1;
    }
    DestroyNumeric(input);
    DestroyList_Sq(prefix); DestroyList_Sq(all); DestroyList_Sq(L);
    return 0;
}
