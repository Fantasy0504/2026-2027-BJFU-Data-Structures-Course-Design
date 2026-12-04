# 课程第 20 关 · 基于知识图谱的股票推荐



## 本地编译和运行

程序读取运行目录中的 `entity.txt` 和 `relation.txt` 构建邻接表，再以 `input.txt` 第一行作为查询实体。以下命令使用临时目录和合成数据副本。

从本关目录执行以下命令。

```sh
stage_dir="$(pwd -P)"
data_dir="$stage_dir/../../demo-data"
run_dir=$(mktemp -d /tmp/stock-recommendation-run.XXXXXX)

c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
    "$stage_dir/基于知识图谱的股票推荐.cpp" -o "$run_dir/stock_recommendation"
cp "$data_dir/entity.txt" "$data_dir/relation.txt" "$run_dir/"

cd "$run_dir"
printf '%s\n' 'C40' > input.txt
./stock_recommendation
wc -l result.txt
head -n 9 result.txt
```

`C40` 推荐样例星桥、样例青帆和样例云汀，共 27 行属性。

## 查询和输出

按顶点表查找实体内容，同名时取首个顶点。直接相连的股票按顶点表顺序输出，每支股票输出一组属性。属性按关系下标 8 到 0 遍历，依次是主营业务、注册地址、城市、省份、行业二级类、行业大类、行业编码、上市交易所和所属机构。

`result.txt` 的每条属性格式为 `股票简称->关系->实体内容`，关系文字采用模板的 `Relationship` 表。实体存在但没有直接相连的股票时，结果文件为空。查无实体时输出 `Entity not found.`。

## 复现回归

```sh
cd "$stage_dir"
python3 tests/test_recommendation.py "$data_dir"
python3 tests/test_recommendation.py "$data_dir" --sanitize
```
