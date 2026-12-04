# 第 15 关 · 基于顺序表的并行股票交易评估

采用华为课程仓库的 02.04 模板。Notebook 各代码单元生成 `Source/stock_trading_evaluation_seq`，包含 `include`、`src`、`ascend`、`scripts` 和 `results`。本地 `source/` 保存相同的工程文件。 [官方实验说明](https://gitcode.com/cann/cann-learning-hub/blob/327675c725522417049855cd5bb8f9bb84186597/contrib/tutorials/data_structure_for_hpc/02_parallel_computing/02.04_extra_stock_trading_evaluation_seq.ipynb)

## 实现

- `include/trades.hpp` 和 `src/seq_list.cpp` 实现 `SqList`、初始化与按输入顺序建表。`src/trade_utils.cpp` 根据目标记录的文件位置筛选同股、同日且截至该笔的记录。
- `stock_partial_sum` 以 `n / p` 和 `n % p` 分配连续区间。使用设备查询到的 AIV 数量约束启动核数。空区间写回零，所有核各搬运一个 32 字节的独立输出槽。`stock_merge_sum` 在同一执行流上由单个 AIV 合并局部结果。
- 两项设备累计值均为 64 位。Host 在上传前检查累计成交额的表示范围。评价用同尺度整数商做精确比较，展示时按 10,000 倍换算为美元每股。

设数据文件有 `M` 条记录、目标前缀有 `n` 条记录、启动 `p` 个 AIV。文件扫描 `O(M)`，顺序表初始化与预留空间 `O(MAXSIZE)`。设备求和工作量 `O(n+p)`，最长核内计算和汇总合计 `O(ceil(n/p)+p)`，设备输入与局部结果空间 `O(n+p)`。

## 复现

在项目根目录执行以下命令。云端运行使用官方脚本自动选择 CANN 安装位置并构建原生 ASC 目标。

```bash
cmake -S huawei-ascend/level15/source -B huawei-ascend/build/level15-cpu -DBUILD_ASCEND=OFF
cmake --build huawei-ascend/build/level15-cpu -j 4
huawei-ascend/build/level15-cpu/stock_common_test
huawei-ascend/build/level15-cpu/stock_vwap_cpu --data demo-data/trades.txt --trade-id 900000001 --diagnostic
bash huawei-ascend/level15/source/scripts/run.sh --data demo-data/trades.txt --trade-id 900000001 --cores 32 --warmup 2 --repeat 10 --diagnostic
```

也可在昇腾 JupyterLab 将 `demo-data/trades.txt` 的副本 放在 02.04 Notebook 同目录，按顺序执行所有单元。§4.3 核对实际运行，§4.4 核对五项实操填空，§5 对照两种设备结果和耗时。 [02.04 复现 Notebook](../notebooks/02.04_extra_stock_trading_evaluation_seq.ipynb)
