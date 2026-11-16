# 控件展示应用

演示应用独立放在 `examples/` 目录，入口为 `examples/main.cpp`，后续逐步扩展为类似 Fluent Gallery 的控件展示应用。展示页面和演示交互代码放在 `examples/`，通用控件实现放在 `src/`，自动化测试放在 `test/`。

当前使用 yuri_lib 的 Window、Splitter、Widget 和 Button 搭建左右分栏界面。左侧最小宽度为 300，包含“首页”按钮；右侧为预留内容的空白区域。分隔线支持拖动，按钮尚未绑定业务操作。

## 构建与运行

在项目根目录执行（依赖配置见 README）：

```bash
cmake -S . -B build -G Ninja -DBUILD_DEMO=ON -DBUILD_TESTING=OFF
cmake --build build --target yuri_demo
./build/examples/yuri_demo
```

Linux 配置时还需添加 `-DCMAKE_CXX_COMPILER=clang++`。Windows 使用对应工具链构建后运行 `build/examples/yuri_demo.exe`；多配置生成器的程序位于对应配置目录中。

`BUILD_DEMO` 与 `BUILD_TESTING` 独立控制演示应用和自动化测试，分别默认为 `OFF` 和 `ON`。只构建测试时可使用 `-DBUILD_DEMO=OFF -DBUILD_TESTING=ON`，随后运行 `ctest --test-dir build --output-on-failure`。

示例需要桌面显示服务与支持 Vulkan 的图形设备，字体使用库默认配置。它是持续运行的交互程序，通过关闭窗口退出，因此不注册为 CTest 自动测试。
