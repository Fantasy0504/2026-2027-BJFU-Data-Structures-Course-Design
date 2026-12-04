# 合成数据

分支默认读取 `demo-data/`。股票、机构、地址、行情、交易编号和成交记录由项目的演示生成器独立生成。城市、行业和交易所名称用于展示筛选和图谱关系。法人、网址、邮箱和电话留空。

| 路径 | 内容 |
| --- | --- |
| `demo-data/stocks.txt` | 12 支虚构股票，每支保留 18 个字段 |
| `demo-data/detail/` | 每支股票 45 条合成日行情，使用分号分隔 |
| `demo-data/entity.txt` | 71 个图谱实体 |
| `demo-data/relation.txt` | 108 条关系三元组，与股票档案对应 |
| `demo-data/trades.txt` | 16 笔合成逐笔成交，供第 15、16 关使用 |

如需生成独立副本，指定一个尚不存在的目录。

```bash
python3 gui/scripts/generate-demo-data.py /tmp/stock-analytics-demo
./gui/scripts/run.sh production --data-dir /tmp/stock-analytics-demo
```

动画工作台的默认数据目录在 `animation-web/config.json` 中配置。工作副本、课设资料和本机密钥可放在 Git 忽略的运行目录或配置文件中。 [动画工作台配置](animation-web/二次开发说明.md)
