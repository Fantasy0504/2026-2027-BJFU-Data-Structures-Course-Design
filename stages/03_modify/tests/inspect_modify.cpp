// 使用真实的顺序表接口，堆统计模式还会重复调用本地程序入口。
#define main modify_program_main
#include "../股票基本信息的修改.cpp"
#undef main

#include <cassert>

#ifdef MODIFY_TEST_ASAN
#include <sanitizer/allocator_interface.h>
#endif

static void TestModify() {
    SqList L;
    assert(ModifyStock(L, "目标 股票", "公司") == nullptr);
    InitList(L);
    assert(ModifyStock(L, "目标 股票", "公司") == nullptr);

    L.length = 3;
    L.elem[1].indusname = "首项";
    L.elem[1].wholecompany = "首项公司";
    L.elem[3].indusname = "空行情";
    L.elem[3].wholecompany = "末项公司";
    stock& target = L.elem[2];
    target.stockcode = "test_target";
    target.indusname = "目标 股票";
    target.wholecompany = "原公司";
    target.sname = "Research and Development";
    target.scopeofbus = "研发:设计 #9";
    target.detail_count = 2;
    target.detail = new stockdetail[2]{
        {"20261124", 10, 11, 12, 9, 25, 280, "01.25%", "+2.50%", 1},
        {"20261123", 9, 10, 12, 8, 20, 200, "02.50%", "-1.25%", -1},
    };
    stockdetail* const originalRows = target.detail;
    stock* const originalTable = L.elem;

    assert(ModifyStock(L, " 目标 股票", "前缀不匹配") == nullptr);
    assert(ModifyStock(L, "目标", "部分匹配") == nullptr);
    assert(CheckStock(L, "目标 股票", "原公司"));

    const string newName = "  新公司: Design #9  ";
    unique_ptr<stock> result(ModifyStock(L, "目标 股票", newName));
    assert(result && result.get() != &target);
    assert(result->wholecompany == newName && target.wholecompany == newName);
    assert(result->detail == originalRows && target.detail == originalRows);
    assert(result->detail_count == 2 && target.detail_count == 2);
    ostringstream fromResult, fromTable;
    Print(result.get(), fromResult);
    Print(&target, fromTable);
    assert(fromResult.str() == fromTable.str());
    assert(L.elem == originalTable && L.length == 3);
    assert(L.elem[1].wholecompany == "首项公司" && L.elem[3].wholecompany == "末项公司");

    unique_ptr<stock> second(ModifyStock(L, "目标 股票", "又一家新公司"));
    assert(second && second->wholecompany == "又一家新公司");
    assert(result->wholecompany == newName && CheckStock(L, "目标 股票", "又一家新公司"));
    result.reset();
    second.reset();
    assert(target.detail == originalRows && target.detail[0].date == "20261124");
    assert(target.detail[1].risefallrate == "-1.25%" && target.detail[1].closeprice == 10);

    unique_ptr<stock> empty(ModifyStock(L, "空行情", ""));
    assert(empty && empty->wholecompany.empty() && L.elem[3].wholecompany.empty());
    assert(empty->detail == nullptr && empty->detail_count == 0);
    empty.reset();
    FreeList(L);
    assert(L.elem == nullptr && L.length == 0);
    FreeList(L);
}

static int ListStocks(const char* stocksPath, const char* detailDir) {
    SqList L;
    try {
        InitList(L);
        ReadFile(L, stocksPath, detailDir);
        for (int i = 1; i <= L.length; ++i) {
            const stock& s = L.elem[i];
            assert(s.detail_count >= 0 && (s.detail == nullptr) == (s.detail_count == 0));
            cout << s.stockcode << '\t' << s.detail_count << '\n';
        }
    } catch (const exception& error) {
        cerr << error.what() << '\n';
        FreeList(L);
        return 1;
    }
    FreeList(L);
    return 0;
}

#ifdef MODIFY_TEST_ASAN
static int CheckHeap(int expectedStatus) {
    if (modify_program_main() != expectedStatus) {
        return 1;
    }
    const size_t before = __sanitizer_get_current_allocated_bytes();
    constexpr int repeats = 4;
    for (int i = 0; i < repeats; ++i) {
        if (modify_program_main() != expectedStatus) {
            return 1;
        }
        const size_t live = __sanitizer_get_current_allocated_bytes();
        if (live != before) {
            cerr << "live allocation changed from " << before << " to " << live << " bytes\n";
            return 1;
        }
    }
    cout << "heap stable: " << before << " -> " << before << " bytes over " << repeats << " runs\n";
    return 0;
}
#endif

int main(int argc, char** argv) {
    if (argc == 1) {
        TestModify();
        cout << "内存检查通过（空表、精确匹配、连续修改、借用行情与独立字符串）\n";
        return 0;
    }
    if (argc == 3) {
#ifdef MODIFY_TEST_ASAN
        if (string(argv[1]) == "--heap") {
            return CheckHeap(stoi(argv[2]));
        }
#endif
        return ListStocks(argv[1], argv[2]);
    }
    cerr << "usage: inspect_modify [STOCKS DETAIL | --heap EXIT_STATUS]\n";
    return 2;
}
