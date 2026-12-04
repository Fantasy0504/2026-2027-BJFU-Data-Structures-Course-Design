# 第 16 关 · 基于二叉树的并行股票交易评估

采用华为课程仓库的 02.05 模板。Notebook 各代码单元生成 `Source/stock_trading_evaluation_tree`，包含 `include`、`src`、`ascend`、`scripts` 和 `results`。本地 `source/` 保存相同的工程文件。 [官方实验说明](https://gitcode.com/cann/cann-learning-hub/blob/327675c725522417049855cd5bb8f9bb84186597/contrib/tutorials/data_structure_for_hpc/02_parallel_computing/02.05_extra_stock_trading_evaluation_tree.ipynb)

## 实现

- `SelectDay` 按文件顺序提取同股同日的全部记录 `A`，并记住目标位置。`SqBiTree` 沿用 `trades[MAXTSIZE]`，`B`、`C` 分别保存子树和和包含当前位置的前缀和。叶子补齐至最小的二次幂，辅助叶子为零。CPU 对累计股数使用与结点同下标的 64 位数组，设备结点的两项累计值均为 64 位。
- `tree_forward` 从底向上把左右孩子合并到双亲。`tree_backward` 从根到叶按层内编号处理三种情况。第一个结点取自身子树和，偶数结点取双亲前缀，其他奇数结点取上一层左邻前缀并加自身子树和。
- Host 每层单独启动 Kernel 并同步执行流。实际核数至多为该层结点数和设备可用 AIV 上界之内的二次幂。设备 B、C 每个结点占 64 字节，跨核写入使用独立缓存行。
- CPU 独立线性扫描作为基准。NPU 运行检查所有 B 子树和以及所有 C 前缀，包括补零位置。交易评价使用目标叶子的设备累计值，判断方法与第 15 关一致。

设 `M` 是文件记录数，`n` 是同股同日记录数，`N` 是补齐叶子数。读取和筛选共 `O(M)`，Host 存储 `O(M+N)`。树工作量与设备空间均为 `O(N)`，每轮共 `2 log₂N + 1` 次 Kernel 调用，使用 `p` 个 AIV 时核内工作和层级依赖合计为 `O(N/p + log N)`，每层还承担实际启动和同步开销。模板的 300,000 个结点上限可容纳 131,072 个补齐叶子。

## 复现

在项目根目录执行以下命令。

```bash
cmake -S huawei-ascend/level16/source -B huawei-ascend/build/level16-cpu -DBUILD_ASCEND=OFF
cmake --build huawei-ascend/build/level16-cpu -j 4
huawei-ascend/build/level16-cpu/stock_common_test
huawei-ascend/build/level16-cpu/stock_vwap_cpu --data demo-data/trades.txt --trade-id 900000001 --diagnostic
bash huawei-ascend/level16/source/scripts/run.sh --data demo-data/trades.txt --trade-id 900000001 --cores 32 --warmup 2 --repeat 10 --diagnostic
```

也可在昇腾 JupyterLab 将 `demo-data/trades.txt` 的副本 放在 02.05 Notebook 同目录，按顺序执行所有单元。§4.3 核对设备遍历，§4.4 核对五项实操填空，§5 展示 CPU 树与 NPU 树的耗时。运行日志中的 `CPU_SERIAL_US` 记录独立串行基准。 [02.05 复现 Notebook](../notebooks/02.05_extra_stock_trading_evaluation_tree.ipynb)
