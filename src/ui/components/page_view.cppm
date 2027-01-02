export module yuri.ui.components:page_view;

import std;
import yuri.core;
import yuri.graphics;
import yuri.ui.animation;
import yuri.ui.core;

using namespace yuri::graphics;
using namespace yuri::ui::animation;

export namespace yuri::ui::components {

/** 按标识切换页面，并将页面绘制限制在容器内。 */
class PageView : public Widget {
public:
  using Widget::Widget;

  /** 停止当前页面的入场动画。 */
  ~PageView() override;

  Signal<std::string_view> page_changed; // 当前页面切换事件

  /**
   * 接管子控件，注册并选中后才将其显示。
   * @param widget 非空的新建子控件
   */
  void add_widget(Widget *widget) override;

  /**
   * 注册页面，页面由当前容器持有，注册后默认隐藏。
   * @param id 非空且唯一的页面标识
   * @param page 以此容器为父控件创建、随容器销毁的页面
   * @return 注册成功时返回 true
   */
  bool add_page(std::string_view id, Widget &page);

  /**
   * 显示已注册的页面。
   * @param id 目标页面标识
   * @param animate 是否显示入场动画
   * @return 当前页面发生变化时返回 true
   */
  bool show_page(std::string_view id, bool animate = true);

  /** 获取当前页面标识，尚未选中页面时返回空字符串。 */
  [[nodiscard]] std::string_view current_page() const noexcept;

  /** 按容器尺寸布局当前页面。 */
  void layout_children() override;

  /**
   * 裁剪并绘制当前页面，动画期间应用淡入、平移和缩放。
   * @param canvas 目标画布
   */
  void render(Canvas *canvas) override;

private:
  using PageMap = std::map<std::string, Widget *, std::less<>>;

  PageMap pages_;                                  // 已注册页面
  PageMap::const_iterator current_ = pages_.end(); // 当前页面
  float transition_progress_ = 1.0f;               // 入场动画进度

  static constexpr float kDuration = 360.0f;   // 入场时长（毫秒）
  static constexpr float kSlideOffset = 38.0f; // 初始纵向偏移
  static constexpr float kScaleFrom = 0.985f;  // 初始缩放比例
};

PageView::~PageView() {
  animation_manager->cancel(&transition_progress_);
}

void PageView::add_widget(Widget *widget) {
  Widget::add_widget(widget);
  widget->set_visible(false);
}

bool PageView::add_page(const std::string_view id, Widget &page) {
  if (id.empty() || std::ranges::find(children_, &page) == children_.end()) {
    return false;
  }
  if (
    std::ranges::find_if(
      pages_,
      [&page](const auto &entry) {
        return entry.second == &page;
      }
    )
    != pages_.end()
  ) {
    return false;
  }

  const bool inserted = pages_.try_emplace(std::string(id), &page).second;
  if (inserted) {
    page.set_visible(false);
  }
  return inserted;
}

bool PageView::show_page(const std::string_view id, const bool animate) {
  const auto target = pages_.find(id);
  if (target == pages_.end() || target == current_) {
    return false;
  }

  if (current_ != pages_.end()) {
    current_->second->set_visible(false);
  }
  current_ = target;
  current_->second->set_visible(true);
  if (animate) {
    transition_progress_ = 0.0f;
    start_animation(0.0f, 1.0f, kDuration, &transition_progress_, CubicBezier::EaseOut());
  } else {
    animation_manager->cancel(&transition_progress_);
    transition_progress_ = 1.0f;
  }
  page_changed.emit(target->first);
  return true;
}

std::string_view PageView::current_page() const noexcept {
  return current_ == pages_.end() ? std::string_view {} : std::string_view(current_->first);
}

void PageView::layout_children() {
  if (current_ == pages_.end()) {
    return;
  }
  auto &page = *current_->second;
  page.set_geometry(local_bounds());
  page.update_layout();
}

void PageView::render(Canvas *canvas) {
  if (current_ == pages_.end() || !current_->second->visible()) {
    return;
  }

  const auto save_count = canvas->save();
  canvas->translate(x_, y_);
  canvas->clip_rect(local_bounds());
  paint(canvas);

  if (transition_progress_ < 1.0f) {
    const float remaining = 1.0f - transition_progress_;
    const float t = 1.0f - remaining * remaining * remaining * remaining;
    const float scale = std::lerp(kScaleFrom, 1.0f, t);
    canvas->save_layer_alpha(t);
    canvas->translate(0.0f, (1.0f - t) * kSlideOffset);
    canvas->translate(width_ * 0.5f, height_ * 0.5f);
    canvas->scale(scale, scale);
    canvas->translate(-width_ * 0.5f, -height_ * 0.5f);
  }

  current_->second->render(canvas);
  canvas->restore_to_count(save_count);
}

} // namespace yuri::ui::components
