# 第 2 关 股票基本信息的删除

本关以股票简称精确匹配顺序表记录。删除成功时，将被删除股票的全部信息写入 `result.txt`，并将剩余基本信息写入 `new_stocks.txt`。未找到时，`result.txt` 写入一行 `删除失败`，且本次不生成 `new_stocks.txt`。


## 编译和运行

使用 Apple Clang 的 C++17 模式，从本目录编译。以下例子将程序、数据副本、查询和结果放在独立运行目录。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-delete.XXXXXX)

cd "$stage_dir"
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    '股票基本信息的删除.cpp' -o "$run_dir/stock_delete"
cp "$data_dir/stocks.txt" "$run_dir/"
cp -R "$data_dir/detail" "$run_dir/"
cd "$run_dir"
printf '%s\n' '样例星桥' > input.txt
./stock_delete
```

`input.txt` 的第一行是完整的股票简称。成功时可在运行目录查看 `result.txt` 和 `new_stocks.txt`。后者可与同一份 `detail/` 一起重新读取。读取或写入错误由 `stderr` 报告，退出码为 1。

## 复现回归测试

沿用上面的 `stage_dir` 和 `data_dir`。脚本编译程序和测试检查器，并创建独立的数据副本。

```sh
cd "$stage_dir"
python3 tests/test_delete.py "$data_dir"
ASAN_OPTIONS=detect_leaks=0:exitcode=99 UBSAN_OPTIONS=halt_on_error=1 \
    python3 tests/test_delete.py "$data_dir" --sanitize
```

## 删除过程与内存所有权

1. 从 `elem[1]` 开始比较 `indusname`，找到第一条精确匹配的记录。找不到时返回 `nullptr`。
2. 创建独立的 `stock` 并复制基本信息。结构体复制会暂时得到相同的 `detail` 指针值，随即清空副本的指针，再为副本分配数组、逐条复制行情。无行情时保留空指针和零条数。构建期间使用 `unique_ptr` 管理临时对象和数组，复制失败时原表仍有效。
3. 复制成功后释放目标槽位原有的 `detail`。从删除位置起将后续元素依次前移。结构体的移动赋值会复制裸指针的地址值，每移动一个元素，都要显式清空来源槽位的指针和条数。
4. 将旧末尾槽清为默认值、将 `length` 减一，再返回独立副本。调用方分别用 `delete[]` 和 `delete` 释放副本的行情及对象，`FreeList` 释放顺序表及其余行情。

原有 `n` 条记录，成功删除第 `i` 条会移动 `n - i` 条。若各位置被删除的概率相同，平均移动次数是 `[(n - 1) + (n - 2) + ... + 0] / n = (n - 1) / 2`。清空旧末槽另有一次常数操作。

## 复杂度

下表用 `d` 表示被删股票的行情条数，按字段长度有界估算。文本长度可变时，比较、复制和写盘还要计入相应的字符串字节数。

| 操作 | 时间 | 辅助或新增空间 |
| --- | --- | --- |
| 按简称查找 | 成功 `O(i)`，失败 `O(n)` | `O(1)`，另计按值传入的简称 |
| 释放旧行情、前移并缩短表 | `O(d + n - i + 1)`，其中前移 `n - i` 次 | `O(1)` |
| 深拷贝 | `O(1 + d)` | `O(1 + d)`，含独立返回对象和数组 |
| 输出被删股票 | `O(1 + d)`，按输出字节数线性增长 | `O(1)`，逐行写入 |
| 保存剩余基本信息 | `O(n)`，按写入字节数线性增长 | `O(1)`，逐条写入 |

## 平台与本地程序

网页模板只补全 `DeleteStock`。平台调用方负责读取、输出和释放。本地独立程序增加输入输出文件处理和 `SaveFile` 调用，符合任务书对 `new_stocks.txt` 的要求。删除函数本身只操作顺序表和被删记录的副本。`submission/accepted_fragment.cpp` 从平台「我的提交」原样归档，函数实现与本地相同。
