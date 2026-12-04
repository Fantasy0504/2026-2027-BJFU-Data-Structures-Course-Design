# 昇腾股票交易评估实验

第 15 关对指定成交之前的前缀进行分区求和。第 16 关建立二叉树，逐层计算子树和及前缀和。两关使用相同的合成逐笔成交，按成交价与前缀 VWAP 的比较给出评估。 [第 15 关](level15/README.md) · [第 16 关](level16/README.md)

`source/` 包含可在本机运行的 CPU 程序和依赖 CANN 的 Ascend C 程序。复现 Notebook 可用本分支的 `demo-data/trades.txt`，从 `900000001` 开始演练。CPU 校验会用独立的线性累计结果核对成交量、成交额、目标位置和评价。 [上游教材及示例](https://gitcode.com/cann/cann-learning-hub) · [上游许可](LICENSE)
