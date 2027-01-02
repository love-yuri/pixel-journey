//
// Created by love-yuri on 2026/1/26.
//

export module yuri.ui.layout.core:base;

import yuri.graphics.types;
import :insets;
import std;

export namespace yuri::ui::layout {

/**
 * 布局策略基类，定义控件的排列、测量和间距接口。
 * @tparam T 参与布局的控件类型
 */
template <typename T>
class Layout {
public:
  /** 析构布局策略。 */
  virtual ~Layout() = default;

  /**
   * 根据父控件的内容区域排列子控件。
   * @param parent 需要排列子控件的父控件
   */
  virtual void apply(T &parent) const = 0;

  /**
   * 测量容器的内容期望尺寸；默认按重叠容器取所有可见子控件的最大占用尺寸。
   * @param parent 待测量的父控件
   * @return 包含子控件外边距、不包含父控件外边距的尺寸
   */
  [[nodiscard]] virtual yuri::graphics::Size measure(const T &parent) const;

  /**
   * 设置子控件间距。
   * @param spacing 非负且有限的子控件间距
   */
  void set_spacing(float spacing) noexcept;

  /** 获取子控件间距。 */
  [[nodiscard]] float spacing() const noexcept {
    return spacing_;
  }

  /**
   * 设置布局内容内边距；不允许内边距的布局忽略该设置。
   * @param padding 内容内边距
   */
  virtual void set_padding(const Insets &padding) noexcept {
    (void)padding;
  }

protected:
  /** 获取持有此布局的控件，布局尚未设置到控件上时返回空指针。 */
  [[nodiscard]] T *owner() const noexcept {
    return owner_;
  }

  /** 使所属控件重新测量和布局，布局尚未设置到控件上时不做任何事。 */
  void invalidate() const noexcept;

  float spacing_ = 0.f; // 子控件间距

private:
  friend T;            // 拥有布局的控件负责建立关联
  T *owner_ = nullptr; // 布局所属控件，用于布局状态变化时标记失效
};

template <typename T>
yuri::graphics::Size Layout<T>::measure(const T &parent) const {
  auto size = yuri::graphics::Size::make_empty();
  for (const auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    size.set(
      std::max(size.width, desired.width + margin.left + margin.right),
      std::max(size.height, desired.height + margin.top + margin.bottom)
    );
  }
  return size;
}

template <typename T>
void Layout<T>::set_spacing(const float spacing) noexcept {
  if (spacing_ == spacing) {
    return;
  }

  spacing_ = spacing;
  invalidate();
}

template <typename T>
void Layout<T>::invalidate() const noexcept {
  if (owner_) {
    owner_->mark_layout_dirty();
  }
}

} // namespace yuri::ui::layout
