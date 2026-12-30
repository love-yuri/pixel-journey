# 控件展示应用

本文以单独接入 `yuri_demo` 的应用项目为例。框架仓库当前不包含该目标。
示例采用 `examples/` 目录，入口为 `examples/main.cpp`，界面由 Vue 单文件组件描述：
`examples/app.vue` 是 demo 根页面，组合了 `counter.vue`（计数器）与 `example.vue`（歌单），
歌单的每一行由子组件 `song_item.vue` 渲染。`yuc` 在构建时把这些 `.vue` 编译成 C++23 模块，
`main.cpp` 只负责创建窗口并挂载生成的 `yuri::views::app::create_app()` 控件树。

当前演示窗口标题为“Yuri UI Vue Demo”，左侧展示计数器卡片，右侧展示歌单卡片：
点击“加一”更新计数并在有计数时启用“重置”；点击歌单行的“播放/暂停”切换当前行，
点击“收藏/已收藏”只修改目标歌曲。窗口空闲时不绘制任何帧：不操作、没有动画时事件循环阻塞，
指针悬停或控件状态变化时才重绘一帧。

## 构建与运行

在项目根目录执行（依赖配置见 README，使用发布包中的 `yuc` 或独立编译器仓库构建的 `yuc`，并可通过 `YUC_EXECUTABLE` 指定路径）：

```bash
cmake -S . -B build -G Ninja -DBUILD_TESTING=OFF
cmake --build build --target yuri_demo
./build/examples/yuri_demo
```

Linux 配置时还需添加 `-DCMAKE_CXX_COMPILER=clang++`。Windows 使用对应工具链构建后运行 `build/examples/yuri_demo.exe`；多配置生成器的程序位于对应配置目录中。

在示例工程的 `examples/CMakeLists.txt` 中先显式
`include("${YURI_SOURCE_DIR}/cmake/yuri-ui-views.cmake")`，再调用 `yuri_add_views(yuri_demo FILES app.vue)`，
生成的视图模块默认位于项目根目录下的 `generated/cppm/`。手写 C++ 模块的导出声明位于
`generated/types/`，可单独运行 `yuc types` 更新。两类文件都由 `yuc` 增量生成。
修改组件后重新构建即可更新 demo，也可运行 `cmake --build build --target yuri_demo_watch` 持续生成源码。
单独预览示例页面时可以直接使用 `yuc check` / `yuc watch --preview` 或 `yuri-ui-preview --ir`：

```bash
yuc check examples/app.vue
yuc ir examples/app.vue --out build/app.ir.json
./build/preview/yuri-ui-preview --ir build/app.ir.json
```

UI 仓库不包含编译器源码；请在独立的 `yuc` 编译器仓库构建或使用发布包中的 `yuc`，并确保它在 PATH 中
或通过 `-DYUC_EXECUTABLE=<path>` 指定。

示例需要桌面显示服务与支持图形 API 的设备，字体使用库默认配置；
它是持续运行的交互程序，通过关闭窗口退出，因此不注册为 CTest 自动测试。

## 扩展约定

- 页面与演示交互优先写在 `.vue` 单文件组件中；`examples/main.cpp` 只保留启动和窗口装配。
- 从入口直接或间接导入的组件会自动加入构建。独立入口需要追加到 `FILES`。
- `.vue` 中暂不支持的能力会影响构建，需先按 [Vue 支持指南](vue.md) 扩展元数据、编译器和样式子集。
- 新增展示页时同步更新本文件，说明入口与操作方式。
- 手工验证清单：控件可见、布局随窗口缩放、悬停/按下状态、信号回调与计数/歌单交互。
