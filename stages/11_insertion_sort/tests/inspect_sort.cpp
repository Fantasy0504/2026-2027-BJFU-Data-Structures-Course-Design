#define main stock_insertion_main
#include "../基于直接插入排序的股票成交量统计.cpp"
#undef main

#include <cassert>

int main() {
    const string date = "20251022";
    stockdetail days[3]{};
    days[0].date = "20251021";
    days[1].date = date;
    days[1].volume = 4;
    days[2].date = date;
    days[2].volume = 1;
    stock stocks[4]{};
    stocks[0].detail = days + 2;
    stocks[0].detail_count = 1;
    stocks[1].detail = days;
    stocks[1].detail_count = 3;
    stocks[3].detail = days + 2;
    stocks[3].detail_count = 1;
    SqList L{stocks, 3};
    SortRecord records[4]{{&stocks[0], 0}};
    SortList SL{records, 3};

    FilterStocksByDate(L, SL, date);
    assert(SL.length == 2);
    assert(records[1].stockPtr == &stocks[1] && records[1].detailIndex == 1);
    assert(records[2].stockPtr == &stocks[3] && records[2].detailIndex == 0);

    int kcn = 10;
    int rmn = 20;
    InsertSort(SL, kcn, rmn);
    assert(kcn == 11 && rmn == 23);
    assert(records[1].stockPtr == &stocks[3] && records[1].detailIndex == 0);
    assert(records[2].stockPtr == &stocks[1] && records[2].detailIndex == 1);
    assert(records[0].stockPtr == &stocks[0] && records[0].detailIndex == 0);
    InsertSort(SL, kcn, rmn);
    assert(kcn == 12 && rmn == 25);
    FilterStocksByDate(L, SL, "20251025");
    InsertSort(SL, kcn, rmn);
    assert(SL.length == 0 && kcn == 12 && rmn == 25);

    vector<stockdetail> reverseDays(maxStocks);
    vector<stock> reverseStocks(maxStocks);
    vector<SortRecord> reverseRecords(maxStocks + 1);
    for (size_t i = 0; i < reverseStocks.size(); ++i) {
        reverseDays[i].volume = static_cast<double>(reverseStocks.size() - i);
        reverseStocks[i].detail = &reverseDays[i];
        reverseStocks[i].detail_count = 1;
        reverseRecords[i + 1] = {&reverseStocks[i], 0};
    }
    SortList reverse{reverseRecords.data(), maxStocks};
    kcn = 0;
    rmn = 0;
    InsertSort(reverse, kcn, rmn);
    assert(kcn == maxStocks * (maxStocks - 1) / 2);
    assert(rmn == kcn + 2 * (maxStocks - 1));
    for (size_t i = 1; i < reverseRecords.size(); ++i) {
        assert(reverseRecords[i].stockPtr == &reverseStocks[reverseStocks.size() - i]);
    }
    assert(reverseRecords[0].stockPtr == nullptr && reverseRecords[0].detailIndex == -1);
    cout << "接口回归通过，覆盖 1-based 下标、首条匹配、计数累加和 5000 条逆序记录\n";
}
