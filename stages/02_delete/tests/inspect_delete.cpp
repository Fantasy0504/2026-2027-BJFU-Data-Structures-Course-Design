// 复用被测程序的实际接口，并在堆统计模式下重复调用程序入口。
#define main delete_program_main
#include "../股票基本信息的删除.cpp"
#undef main

#include <cassert>
#include <cstdint>
#include <tuple>

#ifdef DELETE_TEST_ASAN
#include <sanitizer/allocator_interface.h>
#endif

static stockdetail SampleDay(int slot, int index) {
    const double price = 100.0 * slot + index;
    return {std::to_string(20261120 + index), price, price + 1, price + 2, price - 1,
            price * 10, price * 20, "01.25%", "-2.500%", -0.75};
}

static auto DayFields(const stockdetail& day) {
    return std::tie(day.date, day.openprice, day.closeprice, day.highest, day.lowest,
                    day.volume, day.turnover, day.changerate, day.risefallrate, day.risefallamount);
}

static void AddStock(SqList& L, const std::string& name, int count) {
    const int pos = ++L.length;
    stock& s = L.elem[pos];
    s.stockcode = "test_" + std::to_string(pos);
    s.indusname = name;
    s.sname = "Example: Research and Development";
    s.wholecompany = "测试股份有限公司";
    s.scopeofbus = "许可项目:研究；一般项目:软件开发。";
    s.detail_count = count;
    if (count == 0) {
        return;
    }
    s.detail = new stockdetail[static_cast<std::size_t>(count)];
    for (int row = 0; row < count; ++row) {
        s.detail[row] = SampleDay(pos, row);
    }
}

static void AssertVacated(const stock& slot) {
    assert(slot.detail == nullptr && slot.detail_count == 0);
    assert(slot.stockcode.empty() && slot.indusname.empty() && slot.sname.empty());
}

static void FreeResult(stock* removed) {
    delete[] removed->detail;
    delete removed;
}

static void TestEmptyAndSingle() {
    SqList L;
    stock* missing = DeleteStock(L, "不存在");
    assert(missing == nullptr && L.length == 0 && L.elem == nullptr);
    InitList(L);
    stock* const slots = L.elem;
    missing = DeleteStock(L, "不存在");
    assert(missing == nullptr && L.length == 0 && L.elem == slots);

    AddStock(L, "唯一 股票", 1);
    const auto originalAddress = reinterpret_cast<std::uintptr_t>(L.elem[1].detail);
    stock* removed = DeleteStock(L, "唯一 股票");
    assert(L.length == 0 && L.elem == slots);
    AssertVacated(L.elem[1]);
    assert(removed != nullptr && removed->indusname == "唯一 股票");
    assert(removed->detail_count == 1 && removed->detail != nullptr);
    assert(reinterpret_cast<std::uintptr_t>(removed->detail) != originalAddress);

    FreeList(L);
    assert(L.elem == nullptr && L.length == 0);
    assert(DayFields(removed->detail[0]) == DayFields(SampleDay(1, 0)));
    FreeResult(removed);
    FreeList(L);
}

static void TestConsecutiveDeletes() {
    SqList L;
    InitList(L);
    AddStock(L, "首项", 1);
    AddStock(L, "中间项", 2);
    AddStock(L, "空行情", 0);
    AddStock(L, "末项", 1);

    stockdetail* const headRows = L.elem[1].detail;
    stockdetail* const tailRows = L.elem[4].detail;
    const auto originalAddress = reinterpret_cast<std::uintptr_t>(L.elem[2].detail);
    std::ostringstream before;
    Print(&L.elem[2], before);
    stock* missing = DeleteStock(L, " 中间项");
    assert(missing == nullptr && L.length == 4);
    assert(L.elem[2].indusname == "中间项" && L.elem[4].detail == tailRows);
    assert(reinterpret_cast<std::uintptr_t>(L.elem[2].detail) == originalAddress);

    stock* removed = DeleteStock(L, "中间项");
    assert(removed != nullptr && removed->detail_count == 2 && removed->detail != nullptr);
    assert(reinterpret_cast<std::uintptr_t>(removed->detail) != originalAddress);
    std::ostringstream after;
    Print(removed, after);
    assert(after.str() == before.str());
    assert(DayFields(removed->detail[0]) == DayFields(SampleDay(2, 0)));
    assert(DayFields(removed->detail[1]) == DayFields(SampleDay(2, 1)));
    assert(L.length == 3);
    AssertVacated(L.elem[4]);
    assert(L.elem[1].indusname == "首项" && L.elem[1].detail == headRows);
    assert(L.elem[2].indusname == "空行情" && L.elem[2].detail == nullptr);
    assert(L.elem[3].indusname == "末项" && L.elem[3].detail == tailRows);
    removed->detail[0].date = "改动独立副本";
    FreeResult(removed);
    assert(DayFields(L.elem[1].detail[0]) == DayFields(SampleDay(1, 0)));
    assert(DayFields(L.elem[3].detail[0]) == DayFields(SampleDay(4, 0)));

    missing = DeleteStock(L, "中间项");
    assert(missing == nullptr && L.length == 3 && L.elem[3].detail == tailRows);

    removed = DeleteStock(L, "首项");
    assert(removed != nullptr && removed->indusname == "首项");
    FreeResult(removed);
    assert(L.length == 2 && L.elem[1].indusname == "空行情");
    assert(L.elem[2].indusname == "末项" && L.elem[2].detail == tailRows);
    AssertVacated(L.elem[3]);

    removed = DeleteStock(L, "末项");
    assert(removed != nullptr && removed->indusname == "末项");
    assert(DayFields(removed->detail[0]) == DayFields(SampleDay(4, 0)));
    FreeResult(removed);
    assert(L.length == 1 && L.elem[1].indusname == "空行情");
    AssertVacated(L.elem[2]);

    removed = DeleteStock(L, "空行情");
    assert(removed != nullptr && removed->indusname == "空行情");
    assert(removed->detail == nullptr && removed->detail_count == 0);
    FreeResult(removed);
    assert(L.length == 0);
    AssertVacated(L.elem[1]);
    FreeList(L);
}

static int ListStocks(const char* infoFile, const char* detailDir) {
    SqList L;
    try {
        InitList(L);
        ReadFile(L, infoFile, detailDir);
        for (int i = 1; i <= L.length; ++i) {
            const stock& s = L.elem[i];
            assert(s.detail_count >= 0);
            assert((s.detail == nullptr) == (s.detail_count == 0));
            std::cout << s.stockcode << '\t' << s.detail_count << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        FreeList(L);
        return 1;
    }
    FreeList(L);
    return 0;
}

#ifdef DELETE_TEST_ASAN
static int CheckHeap(int expectedStatus) {
    if (delete_program_main() != expectedStatus) {
        return 1;
    }
    const std::size_t initial = __sanitizer_get_current_allocated_bytes();
    constexpr int repeats = 4;
    for (int i = 0; i < repeats; ++i) {
        if (delete_program_main() != expectedStatus) {
            return 1;
        }
        const std::size_t live = __sanitizer_get_current_allocated_bytes();
        if (live != initial) {
            std::cerr << "live allocation changed from " << initial << " to " << live << " bytes\n";
            return 1;
        }
    }
    std::cout << "heap stable: " << initial << " -> " << initial << " bytes over "
              << repeats << " runs\n";
    return 0;
}
#endif

int main(int argc, char** argv) {
    if (argc == 1) {
        TestEmptyAndSingle();
        TestConsecutiveDeletes();
        std::cout << "unit ownership checks passed\n";
        return 0;
    }
    if (argc == 3) {
#ifdef DELETE_TEST_ASAN
        if (std::string(argv[1]) == "--heap") {
            return CheckHeap(std::stoi(argv[2]));
        }
#endif
        return ListStocks(argv[1], argv[2]);
    }
    std::cerr << "usage: inspect_delete [STOCKS DETAIL | --heap EXIT_STATUS]\n";
    return 2;
}
