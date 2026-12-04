# 在 macOS 运行股票分析工作台

在项目根目录执行，需要 Python 3.11+、CMake、libcurl 7.85+ 和支持 C++17 的编译器。

```bash
bash ./start-macos.sh
```

启动后按终端提示打开本机地址。原生后端构建及使用合成数据的 21 关集成测试可以单独运行。

```bash
bash ./start-macos.sh --build-only
python3 -B animation-web/tests/smoke.py
```

测试在回环地址启动模型替身，用实际图谱文件核对第 21 关引用。 [数据说明](../LOCAL-MATERIALS.md)
