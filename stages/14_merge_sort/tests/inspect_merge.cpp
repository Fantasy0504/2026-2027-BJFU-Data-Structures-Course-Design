#define main stock_merge_sort_main
#include "../基于归并排序的股票成交量统计.cpp"
#undef main

#include <cassert>

int main() {
    DailyVolume records[] = {
        {"index zero", 99}, {"before", 77}, {"left low", 1}, {"left tie", 3},
        {"right low", 2}, {"right tie", 3}, {"after", 88},
    };
    DailyVolume temp[7]{{"temporary zero", 55}};
    SqListDailyVolume DL{records, 6};
    int kcn = 7;
    int rmn = 11;
    Merge(DL, temp, 2, 3, 5, kcn, rmn);
    assert(kcn == 10 && rmn == 15 && DL.length == 6);
    assert(records[2].date == "left low" && records[3].date == "right low");
    assert(records[4].date == "left tie" && records[5].date == "right tie");
    assert(records[0].date == "index zero" && temp[0].date == "temporary zero");
    assert(records[1].date == "before" && records[6].date == "after");
    MergeSort(DL, temp, 1, 0, kcn, rmn);
    MergeSort(DL, temp, 6, 6, kcn, rmn);
    assert(kcn == 10 && rmn == 15 && records[6].date == "after");

    vector<stockdetail> history(maxDailyVolumes + 1);
    for (size_t i = 0; i < history.size(); ++i) {
        history[i].date = "date-" + to_string(i);
        history[i].volume = static_cast<double>(history.size() - i - 1);
    }
    stock stocks[2]{};
    stocks[0].briname = "C36";
    stocks[0].detail = &history.back();
    stocks[0].detail_count = 1;
    stocks[1].briname = "C36";
    stocks[1].detail = history.data();
    stocks[1].detail_count = maxDailyVolumes;
    SqList L{stocks, 1};
    vector<DailyVolume> daily(maxDailyVolumes + 1);
    daily[0] = {"index zero", 99};
    SqListDailyVolume longList{daily.data(), 2};
    industryDailyVolume(L, longList, "C36", kcn, rmn);
    assert(longList.length == maxDailyVolumes && kcn == 10 + 29804 && rmn == 15 + 61808);
    for (int i = 1; i <= maxDailyVolumes; ++i) {
        const DailyVolume& record = longList.elem[i];
        assert(record.volume == static_cast<double>(i));
        assert(record.date == history[static_cast<size_t>(maxDailyVolumes - i)].date);
    }
    assert(daily[0].date == "index zero" && daily[0].volume == 99);

    stocks[1].detail_count = maxDailyVolumes + 1;
    bool capacityError = false;
    try {
        industryDailyVolume(L, longList, "C36", kcn, rmn);
    } catch (const length_error&) {
        capacityError = true;
    }
    assert(capacityError && longList.length == maxDailyVolumes);
    industryDailyVolume(L, longList, "C3", kcn, rmn);
    assert(longList.length == 0 && kcn == 10 + 29804 && rmn == 15 + 61808);
    cout << "接口回归通过，覆盖子区间归并、等量稳定性、计数累加、下标 0、5000 条记录和容量边界\n";
}
