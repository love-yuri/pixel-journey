# 信号

实现 `src/core/signal.cppm`，`import yuri.core;`（`yuri.ui` 也包含）。信号作为控件或服务的
`public` 成员就地声明：

```cpp
Signal<> clicked;             // 无参
Signal<float> scroll_changed; // 带参
```

## 连接

控件和窗口（`WindowBase` 及其派生类）内用 `connect` / `forwarded_signal` / `bind`，
连接归对象，对象销毁自动断开：

```cpp
// lambda：槽写在原地
connect(controls_->previous_clicked, [this] { next(); });
connect(audio.song_changed, [this](const std::shared_ptr<const SongInfo> &song) { play(song); });

// 成员函数，槽是本控件的成员
connect<&MainWindow::close_auxiliary_windows>(closed);

// 成员函数，槽是别的对象
connect<&PlayerBar::toggle_volume_popup>(controls_->volume_clicked);
connect<&PlayerBar::on_song_changed>(player::bass24_player().song_changed);
connect<&PlayerSlider::set_value>(player::bass24_player().volume_changed, slider_);

// 信号转信号：原信号触发时把参数原样转发给目标信号
forwarded_signal(controls_->previous_clicked, previous_clicked);
forwarded_signal(controls_->playback_mode_changed, playback_mode_changed);

// 属性订阅：立即回放一次当前值，之后变化再调用
bind(store::user_profile_store->logged_in, [this](const bool logged_in) { reload(); });
```

`connect` 就是 `events().store(signal.connect(slot))` 的封装，`events()` 是控件或窗口自己的 `Scope`；
`forwarded_signal` 就是 `connect<&Signal<Args...>::emit>(origin, &target)`；
`bind` 就是 `events().store(source.bind(slot))` 的封装，适用于带 `bind(slot)` 的订阅源（如
`Property<T>`）。

非控件、非窗口对象没有 `connect` / `bind`，自己拿 `Connection` 交给 `Scope`：

```cpp
scope_.store(audio_.finished.connect([this] { next(); }));
scope_.store(progress_.bind([this](const float value) { set_progress(value); }));
```

## 发射

```cpp
clicked.emit();
scroll_changed.emit(offset);
```

`emit` 是 public 成员，所以 `&Signal<Args...>::emit` 能当槽用，`forwarded_signal` 就是靠它实现的。

## 生命周期

- `Signal::connect` 返回 `Connection`（`[[nodiscard]]`），必须保存；丢了等于没连。控件的
  `connect` / `bind` / `forwarded_signal` 已经代为保存，不需要再拿返回值。
- 控件和窗口用 `connect` / `bind` / `forwarded_signal` / `events()`，其它对象用 `Scope` 成员；
  `Scope` 放在成员列表最后，保证先断开再析构别的成员。`WindowBase` 的 `Scope` 由框架持有，
  `Window` 在析构、发出 `closed` 之前断开窗口自己的连接，析构期间不再回调已被销毁的派生类。
- 手动断开：`Connection::disconnect()`、`Scope::clear()`。
- 槽在**发射线程**同步执行；后台线程发射要自己 `yuri::ui::dispatcher.post` 切回 UI 线程。
- 发送期间新增的槽下一轮才执行，断开的槽立即失效。

## 现有信号

`Button::clicked`、`ScrollArea::scroll_changed`、`PageView::page_changed`、
`ContextMenu::item_clicked`、`theme::theme_changed()`、`yuri::ui::Window::closed`。
`Property<T>` 的值变化经 `bind(slot)` 订阅（立即回放一次，之后变化再调）。
