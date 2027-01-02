//
// 按主键同步子控件的列表组件
//

export module yuri.ui.components:keyed_repeater;

import std;
import yuri.compat;
import yuri.ui.core;
import yuri.graphics.types;
import yuri.ui.layout.core;

using namespace yuri::graphics;
using yuri::ui::layout::Layout;
using yuri::ui::Widget;

/** 按可见子控件的期望高度垂直堆叠的动态列表布局。 */
class RepeaterLayout final : public Layout<Widget> {
public:
  /**
   * 依次排列可见子控件，并拉伸到列表宽度。
   * @param parent 拥有此布局的列表控件
   */
  void apply(Widget &parent) const override;

  /**
   * 汇总可见子控件的高度和最大宽度。
   * @param parent 拥有此布局的列表控件
   * @return 列表内容期望尺寸
   */
  [[nodiscard]] Size measure(const Widget &parent) const override;
};

export namespace yuri::ui::components {

/** 按键同步直接子控件，保留每个键第一次出现的位置。 */
template <typename Key>
class KeyedRows : public Widget {
public:
  /**
   * 建立纵向列表。
   * @param parent 列表的父控件
   */
  explicit KeyedRows(Widget *parent) : Widget(parent) {
    set_layout(new RepeaterLayout());
  }

  /**
   * 更新行的顺序和内容，平均时间复杂度 O(旧行数 + 新行数)。
   * @param keys 目标键序列
   * @param create 根据下标创建行
   * @param changed 同键内容是否发生变化
   */
  template <typename Factory, typename Changed>
  void sync(const std::vector<Key> &keys, Factory create, Changed changed) {
    std::unordered_map<Key, Widget *> next;
    next.reserve(keys.size());
    std::vector<Widget *> order;
    order.reserve(keys.size());
    std::unordered_set<Widget *> retired;
    for (std::size_t i = 0; i < keys.size(); ++i) {
      const auto &key = keys[i];
      if (next.contains(key)) {
        continue;
      }
      const auto old = items_.find(key);
      Widget *row = nullptr;
      if (old != items_.end() && !changed(key, i)) {
        row = old->second;
      } else {
        row = create(i);
      }
      if (!row) {
        continue;
      }
      next.emplace(key, row);
      order.push_back(row);
    }
    for (const auto &[key, row] : items_) {
      const auto it = next.find(key);
      if (it == next.end() || it->second != row) {
        retired.insert(row);
      }
    }
    destroy_children(retired);
    items_.swap(next);
    children_.swap(order);
    mark_layout_dirty();
  }

  /**
   * 查找已挂载的行。
   * @param key 主键
   */
  [[nodiscard]] Widget *item(const Key &key) const {
    const auto it = items_.find(key);
    return it == items_.end() ? nullptr : it->second;
  }

  /** 已挂载的行数。 */
  [[nodiscard]] std::size_t size() const noexcept {
    return items_.size();
  }

private:
  std::unordered_map<Key, Widget *> items_; // 主键到控件的映射
};

/** 按稳定主键创建、复用和销毁子控件的动态列表。 */
class KeyedRepeater final : public KeyedRows<std::uint64_t> {
public:
  using Key = std::uint64_t;                                   // 列表主键
  using Factory = std::move_only_function<Widget *(Widget &)>; // 子控件创建函数

  /**
   * 创建动态列表。
   * @param factory 子控件创建函数，返回挂载到给定父控件下的控件
   * @param parent 父控件
   */
  explicit KeyedRepeater(Factory factory, Widget *parent = nullptr);

  /**
   * 按主键序列同步子控件：保留已有项，创建缺失项，删除多余项。
   * @param keys 期望的主键序列
   */
  void set_keys(const std::vector<Key> &keys);

  /**
   * 设置相邻项间距。
   * @param spacing 非负间距
   */
  void set_spacing(float spacing) const;

private:
  Factory factory_; // 子控件创建函数
};

} // namespace yuri::ui::components

namespace yuri::ui::components {

KeyedRepeater::KeyedRepeater(Factory factory, Widget *parent) :
  KeyedRows(parent), factory_(std::move(factory)) {
}

void KeyedRepeater::set_keys(const std::vector<Key> &keys) {
  sync(
    keys,
    [this](std::size_t) {
      return factory_ ? factory_(*this) : nullptr;
    },
    [](Key, std::size_t) {
      return false;
    }
  );
}

void KeyedRepeater::set_spacing(const float spacing) const {
  layout<RepeaterLayout>()->set_spacing(std::max(0.0f, spacing));
}

} // namespace yuri::ui::components

void RepeaterLayout::apply(Widget &parent) const {
  float y = 0.0f;
  bool first = true;
  for (auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    if (!first) {
      y += spacing_;
    }
    first = false;

    const auto desired = child->desired_size();
    const auto margin = child->margin();
    const auto &constraints = child->size_constraints();
    const float available_width = std::max(0.0f, parent.width() - margin.left - margin.right);
    const float width = constraints.clamp_width(available_width);
    const float height = constraints.clamp_height(desired.height);
    child->apply_layout_geometry(Rect::make_xywh(margin.left, y + margin.top, width, height));
    y += height + margin.top + margin.bottom;
  }
}

Size RepeaterLayout::measure(const Widget &parent) const {
  float width = 0.0f;
  float height = 0.0f;
  bool first = true;
  for (const auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    if (!first) {
      height += spacing_;
    }
    first = false;

    const auto desired = child->desired_size();
    const auto margin = child->margin();
    width = std::max(width, desired.width + margin.left + margin.right);
    height += desired.height + margin.top + margin.bottom;
  }
  return Size::make(width, height);
}
