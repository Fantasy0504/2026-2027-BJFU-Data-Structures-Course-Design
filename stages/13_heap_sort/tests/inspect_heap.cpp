#define main stock_heap_sort_main
#include "../基于堆排序的股票成交量统计.cpp"
#undef main

#include <cassert>
#include <initializer_list>

static void AssertMaxHeap(const HeapList& H) {
    for (int child = 2; child <= H.length; ++child) {
        assert(SelectedVolume(H.elem[child / 2]) >= SelectedVolume(H.elem[child]));
    }
}

int main() {
    const string date = "20251022";
    stockdetail days[4]{};
    days[0].date = "20251021";
    days[1].date = date;
    days[1].volume = 1;
    days[2].date = date;
    days[2].volume = 8;
    days[3] = days[2];
    stock stocks[6]{};
    for (stock& record : stocks) {
        record.briname = "C32";
    }
    stocks[0].detail = days + 2;
    stocks[0].detail_count = 1;
    stocks[1].detail = days;
    stocks[1].detail_count = 3;
    stocks[2].detail = days + 2;
    stocks[2].detail_count = 1;
    stocks[3].detail = days + 3;
    stocks[3].detail_count = 1;
    stocks[4] = stocks[3];
    stocks[4].briname = "C3";
    SqList L{stocks, 5};
    HeapRecord records[6]{{&stocks[0], 0}};
    HeapList H{records, 5};

    FilterStocks(L, H, "C32", date);
    assert(H.length == 3 && records[0].stockPtr == &stocks[0]);
    assert(records[1].stockPtr == &stocks[1] && records[1].detailIndex == 1);
    assert(records[2].stockPtr == &stocks[2] && records[3].stockPtr == &stocks[3]);

    int kcn = 7;
    int rmn = 11;
    CreatHeap(H, kcn, rmn);
    AssertMaxHeap(H);
    assert(kcn == 9 && rmn == 14);
    assert(records[1].stockPtr == &stocks[2] && records[2].stockPtr == &stocks[1]);
    assert(records[3].stockPtr == &stocks[3]);
    HeapAdjust(H, 1, H.length, kcn, rmn);
    assert(kcn == 11 && rmn == 16);
    assert(records[1].stockPtr == &stocks[2] && records[3].stockPtr == &stocks[3]);
    HeapAdjust(H, 1, 1, kcn, rmn);
    assert(kcn == 11 && rmn == 18);
    HeapAdjust(H, 1, 0, kcn, rmn);
    FilterStocks(L, H, "C32", "20251025");
    CreatHeap(H, kcn, rmn);
    assert(H.length == 0 && kcn == 11 && rmn == 18);
    assert(records[0].stockPtr == &stocks[0] && records[0].detailIndex == 0);

    vector<stockdetail> largeDays(maxStocks);
    vector<stock> largeStocks(maxStocks);
    vector<HeapRecord> largeRecords(maxStocks + 1);
    for (bool equalVolumes : {false, true}) {
        for (size_t i = 0; i < largeStocks.size(); ++i) {
            largeDays[i].volume = equalVolumes ? 8.0 : static_cast<double>(i + 1);
            largeStocks[i].detail = &largeDays[i];
            largeStocks[i].detail_count = 1;
            largeRecords[i + 1] = {&largeStocks[i], 0};
        }
        HeapList large{largeRecords.data(), maxStocks};
        kcn = 0;
        rmn = 0;
        CreatHeap(large, kcn, rmn);
        if (equalVolumes) {
            assert(kcn == maxStocks - 1 && rmn == 2 * (maxStocks / 2));
        }
        for (size_t rank = 0; rank < 3; ++rank) {
            AssertMaxHeap(large);
            size_t expected = largeStocks.size() - rank - 1;
            if (equalVolumes) {
                expected = rank == 0 ? 0 : largeStocks.size() - rank;
            }
            assert(large.elem[1].stockPtr == &largeStocks[expected]);
            large.elem[1] = large.elem[large.length];
            --large.length;
            HeapAdjust(large, 1, large.length, kcn, rmn);
        }
        AssertMaxHeap(large);
        assert(largeRecords[0].stockPtr == nullptr && largeRecords[0].detailIndex == -1);
    }
    cout << "接口回归通过，覆盖下标 0、首条匹配、同量规则、计数累加及 5000 条记录建堆和 Top3\n";
}
