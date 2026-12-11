# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Build Skia (first time only)
python script/setup_skia.py

# Configure and build
mkdir -p build && cd build
cmake .. -G Ninja # if you are linux please add -DCMAKE_CXX_COMPILER=clang++
cmake --build .

# Run tests
ctest
```

- CMake >= 4.0 + Ninja required
- C++23 with modules, compiler: MSVC >= 19.38 / GCC >= 15.0 / Clang >= 19.0
- Windows: uses vcpkg (`E:/love-yuri/github/vcpkg` or `$VCPKG_ROOT`), static CRT
- Linux: forces clang++, links additional system libs (fontconfig, freetype, icu, harfbuzz, etc.)
- Skia is a prebuilt static lib from hardcoded paths (`C:/skia` on Windows, `/home/yuri/github/skia` on Linux)

## Architecture

This is a C++23 UI framework (`yuri_lib`) built on Vulkan + Skia + GLFW. The project language is Chinese (comments, commit messages, docs).

### Module Dependency Graph (bottom-up)

```
configuration (is_debug_mode, vulkan constants)
       │
  ┌────┼────┬────┐
  core vulkan glfw skia
  │    │    │    │
  └────┴────┴────┘
       │
      ui (core, components, layout, render, animation, algorithm)
```

- **core** — Signal/Slot, logging, profiling (FPS counter, frame clock), type traits, UUID
- **vulkan** — Wraps vulkan-hpp via module barrier pattern; global singleton `vulkan_context` manages device/queue/command pool; detail helpers for Instance/Swapchain creation
- **glfw** — Window creation + Vulkan surface + swapchain + per-frame resources (`render_frame`, `WindowContext`). `glfw::Window` inherits `ui::Widget` and runs the main loop (acquire → update → layout → render → present → poll)
- **skia** — Re-exports Skia types via module barrier; `create_surface()` wraps Vulkan images into SkSurface; `SkPaintBuilder` fluent API; font/color resources
- **ui** — The main framework:
    - **core/** — `Widget` base class: parent-child tree, mouse event hit-testing/propagation, layout dirty flags, animation integration via `startAnimation<T>()`; `WindowBase`, `Property`, `Themed`
    - **components/** — 通用控件：`Box`, `Border`, `Button`, `Label`, `Image`, `Avatar`, `Splitter`, `ScrollArea`, `Divider`, `Sparkline`, `ProgressBar`, `Notification` 等
    - **layout/** — `Layout<Widget>` template (friend of Widget, calls `setGeometry()`). HBox/VBox distribute equally. `StackLayout` shows a single child at a time (`show(index)` / `show(child)`), owns child visibility and measures as the max of all children. `Alignment` is bitmask-based. `LayoutDirty` propagates up the tree
    - **render/** — `RenderNode` base → `RenderBackground`, `RenderBorder`, `RenderText`, `RenderSvg`. Widget owns render nodes, calls them during `paint()`
    - **animation/** — `IAnimation` interface, `LinearAnimation<T>` / `BezierAnimation<T>` (requires `CanLerp` concept). Global `AnimationManager` singleton updates per frame
    - **algorithm/** — Generic `lerp<T>()` with `SkColor` specialization (HSV interpolation)

### Key Design Patterns

- **Module barrier**: Low-level C headers (vulkan-hpp, GLFW, Skia) included in global module fragment, re-exported as C++ modules
- **Singletons**: `vulkan_context`, `animation_manager`, `frame_clock` as global pointers
- **Composite tree**: `Widget` parent-child with recursive render and event dispatch
- **Signal/Slot**: Custom `Signal<Args...>` + `function_ref` for callbacks (e.g. `Button::clicked`)
- **Friend-based layout access**: `Layout<Widget>` is friend of `Widget` to set geometry directly

### Coding Conventions

代码规范请读取 项目目录下 docs/style.md 获取；其余专题文档（主题、DSL、信号、动画）见 docs/README.md

### File Conventions

- `.cppm` — C++ module implementation units
- `.ixx` — C++ module interface units (used for vulkan/api, vulkan/detail, skia, glfw context, configuration)
- Each module subdirectory has an aggregator file (e.g. `ui.cppm`) that re-exports its sub-modules
- clang-format: LLVM-based, 2-space indent, 100 column limit, pointer right-aligned, `BinPackParameters: false`

### Demo / Tests

- `examples/main.cpp` — 独立控件展示应用入口，构建目标为 `yuri_demo`，后续扩展为控件 Gallery；由 `BUILD_DEMO` 控制，默认关闭，不注册为 CTest
- `test/` — CTest 自动化测试，由 `BUILD_TESTING` 独立控制

### Project Roles

- `src/` — 通用 UI 框架（yuri_lib），服务于上层应用
- `examples/` — 控件展示应用及演示交互代码
- `test/` — 自动化测试
