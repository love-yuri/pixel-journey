# 动画

实现 `src/ui/animation/`，`import yuri.ui.animation;`（`yuri.ui` 也包含）。

```cpp
// 控件内：setter 成员函数，this 作为去重键
start_animation<&ScrollArea::set_scrollbar_feedback>(
  scrollbar_t_, 1.0f, kActivateMs, CubicBezier::EaseOut()
);

// 不传曲线就是线性
start_animation<&NotificationCard::set_opacity>(opacity_, 1.0f, kFadeInMs);

// 直接写数值成员，不走 setter
start_animation(0.0f, 1.0f, kDuration, &transition_progress_, CubicBezier::EaseOut());

// 不在控件里：全局管理器
animation_manager->start(0.f, 30.f, 100.f, &value);
animation_manager->start<&Panel::set_offset>(0.f, 24.f, 220.f, panel);

// 取消：值地址，或成员 setter 版的对象地址
animation_manager->cancel(&transition_progress_);
animation_manager->cancel(this);
```

曲线：

```cpp
CubicBezier::Linear();    // 无缓动
CubicBezier::Ease();      // 默认过渡
CubicBezier::EaseIn();    // 慢起快停
CubicBezier::EaseOut();   // 快起慢停
CubicBezier::EaseInOut(); // 两端慢中间快
CubicBezier(0.2f, 0.8f, 0.2f, 1.0f); // 自定义 x1, y1, x2, y2
```

说明：

- `duration` 单位毫秒；时间基准是 `frame_clock.now`（微秒）。
- 值类型要满足 `CanLerp`（支持 `a + b`、`a - b`、`a * t`），`yuri::graphics::Color` 有特化。
- 同一目标（对象 + setter，或值地址）只保留最新一条动画；中途接续时 `from` 传当前值，不会跳变。
- 每帧 `animation_manager->update()` 推进。控件通过 `start_animation` 发起的动画会记下所属的窗口，每推进一帧只向这个窗口请求重绘。
- 影响布局的属性在 setter 里 `mark_layout_dirty()`；只影响绘制的值不用管。
- 控件析构前 `cancel(this)`，值动画 `cancel(&value)`，否则动画表里留悬空指针。宿主（窗口）销毁时会自动取消它发起的动画。
- 结束的那一帧同样向宿主请求重绘，终值写进去之后会被画出来，setter 不用为此另外请求重绘。

定时任务用 `yuri::timer::interval`（固定间隔）或 `yuri::timer::timeout`（延时一次），回调在后台线程执行，
访问控件前用 `yuri::ui::dispatcher.post` 回到 UI 线程并带上控件存活标记；需要延迟一段时间再执行用
`yuri::ui::dispatcher.post_delayed(时长, 任务)`，到期后由事件循环在 UI 线程执行。投递会唤醒空闲的事件循环。这些都不是动画。
