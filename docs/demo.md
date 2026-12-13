# 控件展示应用

演示应用独立放在 `examples/` 目录，入口为 `../examples/main.cpp`，后续逐步扩展为类似 Fluent Gallery 的控件展示应用。展示页面和演示交互代码放在 `examples/`，通用控件实现放在 `src/`，自动化测试放在 `test/`。

当前使用 yuri_lib 的 Window、Splitter、Widget、Button 和 NotificationContainer 搭建左右分栏界面。窗口不是控件，控件树挂在 `window.content()` 上；左侧最小宽度为 300，包含“首页”和“弹出通知”按钮，右侧为预留内容的空白区域。分隔线支持拖动，指针靠近时变粗并切换为左右调整的指针形状。点击“弹出通知”在右上角显示一条通知，到达停留时间后自动消失，用来演示后台定时任务唤醒空闲的事件循环。

窗口空闲时不绘制任何帧：不操作、没有动画时事件循环阻塞，指针悬停或按钮状态变化时才重绘一帧。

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

## 扩展约定

- 演示代码按控件或场景拆成独立函数（如 `create_left_widget`），`main` 只负责组装。
- 新增展示页优先用 DSL 描述界面，减少手工 `new` 与布局设置，节点用法见 [DSL 文档](dsl/README.md)。
- 交互接线用信号，数值过渡用动画，分别见 [信号](signal.md) 与 [动画](animation.md)。
- 新增展示页时同步更新本文件，说明入口与操作方式。
- 手工验证清单：控件可见、布局随窗口缩放、悬停/按下状态、信号回调与动画表现。

