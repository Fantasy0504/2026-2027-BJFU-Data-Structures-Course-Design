#define main stock_quick_sort_main
#include "../基于快速排序的股票交易量统计.cpp"
#undef main

#include <cassert>
#include <initializer_list>

int main() {
    const string date = "20251022";
    stockdetail days[4]{};
    days[0].date = "20251021";
    days[1].date = date;
    days[1].volume = 6;
    days[2].date = date;
    days[2].volume = 1;
    days[3].date = date;
    days[3].volume = 2;
    stock stocks[6]{};
    for (stock& record : stocks) {
        record.city = "上海市";
    }
    stocks[0].detail = days + 2;
    stocks[0].detail_count = 1;
    stocks[1].detail = days;
    stocks[1].detail_count = 3;
    stocks[2].city = "深圳市";
    stocks[2].detail = days + 2;
    stocks[2].detail_count = 1;
    stocks[3] = stocks[2];
    stocks[3].city = "上海";
    stocks[4].detail = days + 3;
    stocks[4].detail_count = 1;
    SqList L{stocks, 5};
    SortRecord records[6]{{&stocks[0], 0}};
    SortList SL{records, 5};

    FilterStocksByCityAndDate(L, SL, "上海市", date);
    assert(SL.length == 2);
    assert(records[0].stockPtr == &stocks[0]);
    assert(records[1].stockPtr == &stocks[1] && records[1].detailIndex == 1);
    assert(records[2].stockPtr == &stocks[4] && records[2].detailIndex == 0);

    int kcn = 7;
    int rmn = 11;
    const int pivot = Partition(SL, 1, 2, kcn, rmn);
    assert(pivot == 2 && kcn == 9 && rmn == 15);
    assert(records[0].stockPtr == &stocks[1] && records[0].detailIndex == 1);
    assert(records[1].stockPtr == &stocks[4] && records[1].detailIndex == 0);
    assert(records[2].stockPtr == &stocks[1] && records[2].detailIndex == 1);
    QuickSort(SL, kcn, rmn);
    assert(kcn == 10 && rmn == 19);
    const int singleton = Partition(SL, 2, 2, kcn, rmn);
    assert(singleton == 2 && kcn == 10 && rmn == 21);
    assert(records[1].stockPtr == &stocks[4] && records[2].stockPtr == &stocks[1]);
    FilterStocksByCityAndDate(L, SL, "上海市", "20251025");
    QuickSort(SL, kcn, rmn);
    assert(SL.length == 0 && kcn == 10 && rmn == 21);

    vector<stockdetail> largeDays(maxStocks);
    vector<stock> largeStocks(maxStocks);
    vector<SortRecord> largeRecords(maxStocks + 1);
    for (int direction : {1, -1, 0}) {
        for (size_t i = 0; i < largeStocks.size(); ++i) {
            largeDays[i].volume = static_cast<double>(maxStocks) +
                                  static_cast<double>(direction) * static_cast<double>(i);
            largeStocks[i].detail = &largeDays[i];
            largeStocks[i].detail_count = 1;
            largeRecords[i + 1] = {&largeStocks[i], 0};
        }
        SortList large{largeRecords.data(), maxStocks};
        kcn = 0;
        rmn = 0;
        QuickSort(large, kcn, rmn);
        // 逆序输入交替选择最大、最小枢轴。最大枢轴额外触发一次右侧比较。
        const int extra = direction == -1 ? maxStocks / 2 : 0;
        assert(kcn == maxStocks * (maxStocks - 1) / 2 + extra);
        assert(rmn == 4 * (maxStocks - 1));
        for (size_t i = 1; i < largeRecords.size(); ++i) {
            const size_t original = direction == -1 ? largeStocks.size() - i : i - 1;
            assert(largeRecords[i].stockPtr == &largeStocks[original]);
            assert(largeRecords[i].detailIndex == 0);
        }
    }
    cout << "接口回归通过，覆盖 1-based 下标、枢轴暂存、自赋值、计数累加及 5000 条有序、逆序、等量记录\n";
}
