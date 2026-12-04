# 课程第 19 关 · 基于邻接表的股票知识图谱构建



## 本地编译和运行

程序从运行目录读取 `entity.txt` 和 `relation.txt`，将全部弧逐行写入 `result.txt`。以下命令在临时目录运行，用合成数据的副本构图。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-graph-run.XXXXXX)

c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    "$stage_dir/基于邻接表的股票知识图谱构建.cpp" -o "$run_dir/stock_graph"
cp "$data_dir/entity.txt" "$data_dir/relation.txt" "$run_dir/"

cd "$run_dir"
./stock_graph
wc -l result.txt
head -n 4 result.txt
```

合成样例构成 71 个顶点和 216 条弧。每行写出起点内容、关系下标和终点内容，字段间用一个空格分隔。

## 构图与遍历

顶点按实体文件的行序加入邻接表，保留同名记录。端点按内容查找，同名时使用首次出现的顶点。对关系文件中的每条三元组，先将正向弧插在起点链表头部，再将反向弧插在终点链表头部。输出时依次遍历顶点表及每个顶点的弧链。

关系下标 0 到 8 依次对应所属机构、上市于、具有行业编码、属于行业大类、属于行业二级类、位于省份、位于城市、具有注册地址和主营业务为。

## 复现回归

```sh
cd "$stage_dir"
python3 tests/test_graph.py "$data_dir"
python3 tests/test_graph.py "$data_dir" --sanitize
```
