export module yuri.ui.dsl:list;

import std;
import :base;
import yuri.ui.core;
import yuri.ui.runtime;
import yuri.ui.components;
import yuri.graphics.types;

namespace yuri::ui::dsl::detail {

/** 列表声明，由多次挂载共享。 */
template <typename T, typename Key>
struct ListOptions {
  std::function<Key(const T &, std::size_t)> key;          // 根据数据及全局下标提取键
  std::function<Create(const T &, std::size_t)> item;      // 数据到行节点
  std::function<Create(Expression<const T &>)> bound_item; // 将整行作为响应式 prop 传入
  std::function<void()> reach_end;                         // 到达末尾
  bool indexed = false;                                    // 行内容是否依赖下标
  float height = 48.f;                                     // 固定行距
  std::size_t overscan = 2;                                // 两端额外挂载的行数
  std::size_t prefetch = 0;                                // 距末尾多少行开始请求下一页
};

/** 虚拟列表只向父布局申请可分配空间，滚动范围仍由内容层的总高度决定。 */
class ListViewport final : public components::ScrollArea {
public:
  using ScrollArea::ScrollArea;

protected:
  /** 整份数据的高度不能参与外层盒布局的伸缩计算。 */
  [[nodiscard]] graphics::Size measure_content() const override {
    return graphics::Size::make_empty();
  }
};

/** 整行直接传给子组件时，主键决定生命周期，数据变化只通知组件的绑定。 */
template <typename T, typename Key>
class BoundRows final : public components::KeyedRows<Key> {
public:
  using Options = ListOptions<T, Key>;

  BoundRows(Widget &parent, std::shared_ptr<Options> options) :
    components::KeyedRows<Key>(&parent), options_(std::move(options)) {
  }

  void set_items(const std::vector<T> &values) {
    // 常规采样只改读数，键序不变时无需重排子控件。
    if (values.size() == records_.size() && values.size() == keys_.size()) {
      std::size_t i = 0;
      for (; i < values.size() && options_->key(values[i], i) == keys_[i]; ++i) {}
      if (i == values.size()) {
        for (i = 0; i < values.size(); ++i) {
          refresh(keys_[i], values[i]);
        }
        return;
      }
    }
    keys_.clear();
    keys_.reserve(values.size());
    for (std::size_t i = 0; i < values.size(); ++i) {
      keys_.push_back(options_->key(values[i], i));
    }
    this->sync(
      keys_,
      [&](std::size_t i) {
        auto [it, inserted] = records_.try_emplace(keys_[i], values[i]);
        return options_->bound_item(it->second.expression())(*this);
      },
      [&](const Key &key, std::size_t i) {
        refresh(key, values[i]);
        return false;
      }
    );
    std::erase_if(records_, [&](const auto &entry) {
      return !this->item(entry.first);
    });
  }

private:
  void refresh(const Key &key, const T &value) {
    auto &record = records_.at(key);
    if constexpr (std::equality_comparable<T>) {
      if (record.get() == value) {
        return;
      }
    }
    record.set(value);
  }

  std::shared_ptr<Options> options_;
  std::unordered_map<Key, Property<T>> records_;
  std::vector<Key> keys_;
};

/** 仅为视口及预加载范围维护控件与键索引。 */
template <typename T, typename Key, bool Lazy>
class ListRows final : public components::KeyedRows<Key> {
public:
  using Options = ListOptions<T, Key>;

  /**
   * 创建列表，虚拟列表的父控件负责滚动。
   * @param parent 父控件
   * @param options 行创建与布局选项
   */
  ListRows(Widget &parent, std::shared_ptr<Options> options) :
    components::KeyedRows<Key>(&parent), options_(std::move(options)) {
    if constexpr (Lazy) {
      auto &scroll = static_cast<components::ScrollArea &>(parent);
      this->connect(scroll.scroll_changed, [this, &scroll](const float offset) {
        update_range(offset, scroll.height());
      });
      scroll_ = &scroll;
    }
  }

  /**
   * 数据变动时仅对已挂载行进行内容比较。
   * @param values 新数据快照
   */
  template <typename Values>
  void set_items(Values &&values) {
    const auto previous_count = count_;
    // Property 的值由绑定的读函数持有，直接访问原向量。map 的临时结果则接管存储。
    if constexpr (std::is_lvalue_reference_v<Values>) {
      values_ = &values;
    } else {
      mapped_ = std::move(values);
      values_ = &mapped_;
    }
    count_ = values_->size();
    if constexpr (Lazy) {
      this->set_preferred_height(static_cast<float>(count_) * options_->height);
      if (count_ != previous_count) {
        at_end_ = false;
      }
      update_range(scroll_->scroll_offset(), scroll_->height(), true);
    } else {
      sync_range(0, count_, true);
    }
  }

  /** 虚拟行基于全局下标定位，不为跳过的行创建占位对象。 */
  void layout_children() override {
    if constexpr (!Lazy) {
      Widget::layout_children();
    } else {
      for (auto *row : this->children()) {
        const auto margin = row->margin();
        const auto y = static_cast<float>(mounted_.at(row).index) * options_->height;
        row->apply_layout_geometry(
          graphics::Rect::make_xywh(
            margin.left,
            y + margin.top,
            std::max(0.f, this->width() - margin.left - margin.right),
            std::max(0.f, options_->height - margin.top - margin.bottom)
          )
        );
        row->update_layout();
      }
    }
  }

private:
  /**
   * 根据视口计算半开区间，跨行或数据更新时才同步。
   * @param offset 滚动偏移
   * @param height 视口高度
   * @param changed 数据是否更新
   */
  void update_range(const float offset, const float height, const bool changed = false) {
    const auto size = count_;
    const float step = options_->height;
    const auto first = std::min(size, static_cast<std::size_t>(offset / step));
    const auto last = std::min(size, static_cast<std::size_t>(std::ceil((offset + height) / step)));
    const auto begin = first - std::min(first, options_->overscan);
    const auto end = height > 0 ? last + std::min(size - last, options_->overscan) : begin;
    if (begin != begin_ || end != end_ || (changed && !same_rows(begin, end))) {
      sync_range(begin, end, changed);
      this->update_layout();
    }

    // 预取按滚轮将要到达的位置判断，不用为尚不可见的整页记录创建控件。
    auto edge = last;
    if (options_->prefetch && scroll_->scroll_target() > offset) {
      const auto target = std::ceil((scroll_->scroll_target() + height) / step);
      edge = std::min(size, static_cast<std::size_t>(target));
    }
    const bool reached = size && height > 0 && size - edge <= options_->prefetch;
    if (reached && !at_end_ && options_->reach_end) {
      // 分页可能立即写回数据，避开当前布局和滚动分发。
      const auto token = std::make_shared<bool>(true);
      pending_ = token;
      dispatcher.post([weak = std::weak_ptr(token), options = options_] {
        if (weak.lock()) {
          options->reach_end();
        }
      });
    }
    if (!reached) {
      pending_.reset();
    }
    at_end_ = reached;
  }

  /** 追加的数据在挂载区外时，原有行的键和内容不变，无需重建索引和布局。 */
  [[nodiscard]] bool same_rows(std::size_t begin, std::size_t end) const {
    if constexpr (!std::equality_comparable<T>) {
      return false;
    } else {
      if (mounted_.size() != end - begin) {
        return false;
      }
      for (const auto &[row, snapshot] : mounted_) {
        const auto i = snapshot.index;
        const auto &value = (*values_)[i];
        if (snapshot.value != value || this->item(options_->key(value, i)) != row) {
          return false;
        }
      }
      return true;
    }
  }

  /**
   * 按主键保留重叠范围，重建同键但内容改变的行。
   * @param begin 起始下标
   * @param end 结束下标
   * @param changed 数据是否更新
   */
  void sync_range(const std::size_t begin, const std::size_t end, const bool changed) {
    const auto &values = *values_;
    std::vector<Key> keys;
    keys.reserve(end - begin);
    for (auto i = begin; i < end; ++i) {
      keys.push_back(options_->key(values[i], i));
    }
    this->sync(
      keys,
      [&](const std::size_t i) {
        return options_->item(values[begin + i], begin + i)(*this);
      },
      [&](const Key &key, const std::size_t i) {
        if (!changed) {
          return false;
        }
        const auto &old = mounted_.at(this->item(key));
        if (options_->indexed && old.index != begin + i) {
          return true;
        }
        if constexpr (std::equality_comparable<T>) {
          return old.value != values[begin + i];
        }
        return true;
      }
    );
    // 仅为挂载行留存比较用快照，滚动时重叠行无需复制。
    std::unordered_map<Widget *, Row> next;
    next.reserve(keys.size());
    for (std::size_t i = 0; i < keys.size(); ++i) {
      auto *row = this->item(keys[i]);
      if (!row || next.contains(row)) {
        continue;
      }
      if (auto entry = mounted_.extract(row)) {
        entry.mapped().index = begin + i;
        next.insert(std::move(entry));
      } else {
        next.try_emplace(row, begin + i, values[begin + i]);
      }
    }
    mounted_.swap(next);
    begin_ = begin;
    end_ = end;
  }

  std::shared_ptr<Options> options_; // 创建选项

  struct Row {
    std::size_t index; // 全局下标
    T value;           // 比较同键数据是否更新
  };

  std::vector<T> mapped_;                     // 表达式返回的临时向量
  const std::vector<T> *values_ = &mapped_;   // 绑定源拥有原始数据
  std::size_t count_ = 0;                     // 数据总数
  std::unordered_map<Widget *, Row> mounted_; // 仅缓存当前挂载行
  components::ScrollArea *scroll_ = nullptr;  // 虚拟列表视口
  std::size_t begin_ = 0;                     // 挂载范围起点
  std::size_t end_ = 0;                       // 挂载范围终点
  bool at_end_ = false;                       // 是否已进入本页的预取范围
  std::shared_ptr<bool> pending_;             // 取消过期的分页请求
};

} // namespace yuri::ui::dsl::detail

export namespace yuri::ui::dsl {

/** 按键同步的纵向列表。 */
template <typename Source, bool Lazy, typename Key = std::size_t>
class ListNode final : public NodeBase {
public:
  using Item = Source::ValueType::value_type;
  using Options = detail::ListOptions<Item, Key>;
  using Target = std::conditional_t<Lazy, components::ScrollArea, Widget>;

  /**
   * 保存数据来源。
   * @param source 列表表达式
   */
  explicit ListNode(Source source) : source_(std::move(source)) {
  }

  /**
   * 指定固定行高，包括行外边距。
   * @param height 有限正数
   */
  ListNode &&item_height(const float height) &&
    requires Lazy
  {
    if (!std::isfinite(height) || height <= 0) {
      throw std::invalid_argument("行高必须为有限正数");
    }
    options_.height = height;
    return std::move(*this);
  }

  /**
   * 设置上下额外挂载的行数。
   * @param count 每侧的行数
   */
  ListNode &&overscan(const std::size_t count) &&
    requires Lazy
  {
    options_.overscan = count;
    return std::move(*this);
  }

  /**
   * 提前触发分页，不扩大控件挂载范围。默认只在末行可见时触发。
   * @param rows 视口下方剩余的行数阈值
   */
  ListNode &&prefetch(const std::size_t rows) &&
    requires Lazy
  {
    options_.prefetch = rows;
    return std::move(*this);
  }

  /**
   * 指定主键，支持成员指针与函数。
   * @param fn 提取行主键
   */
  template <typename F>
  auto key(F fn) && {
    auto extract = [fn = std::move(fn)](const Item &item, const std::size_t index) mutable {
      if constexpr (std::invocable<F &, const Item &, std::size_t>) {
        return std::invoke(fn, item, index);
      } else {
        return std::invoke(fn, item);
      }
    };
    using K = std::invoke_result_t<decltype(extract) &, const Item &, std::size_t>;
    ListNode<Source, Lazy, K> result(std::move(source_));
    result.common_props() = take_props();
    result.ref_ = std::move(ref_);
    result.options_.key = std::move(extract);
    result.options_.item = std::move(options_.item);
    result.options_.bound_item = std::move(options_.bound_item);
    result.options_.reach_end = std::move(options_.reach_end);
    result.options_.indexed = options_.indexed;
    result.options_.height = options_.height;
    result.options_.overscan = options_.overscan;
    result.options_.prefetch = options_.prefetch;
    return result;
  }

  /**
   * 声明每行节点。
   * @param fn 根据数据创建节点
   */
  template <typename F>
  ListNode &&item(F fn) && {
    options_.bound_item = {};
    options_.indexed = std::invocable<F &, const Item &, std::size_t>;
    options_.item = [fn = std::move(fn)](const Item &item, const std::size_t index) mutable {
      if constexpr (std::invocable<F &, const Item &, std::size_t>) {
        return detail::to_create(std::invoke(fn, item, index));
      } else {
        return detail::to_create(std::invoke(fn, item));
      }
    };
    return std::move(*this);
  }

  /** 以稳定的行表达式挂载子组件，适用于频繁更新的非虚拟列表。 */
  template <typename F>
  ListNode &&bind_item(F fn) &&
    requires(!Lazy)
  {
    options_.item = {};
    options_.bound_item = [fn = std::move(fn)](Expression<const Item &> item) mutable {
      return detail::to_create(std::invoke(fn, std::move(item)));
    };
    return std::move(*this);
  }

  /**
   * 进入预取范围时请求下一页。短页追加后仍在范围内时会继续请求。
   * @param callback 分页回调
   */
  ListNode &&on_reach_end(std::function<void()> callback) &&
    requires Lazy
  {
    options_.reach_end = std::move(callback);
    return std::move(*this);
  }

  /**
   * 取得滚动视口或普通列表容器。
   * @param out 接收指针的变量
   */
  template <detail::RefTarget<Target> T>
  ListNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 挂载列表并订阅数据变化。 */
  Create take() && {
    if (!options_.key || (!options_.item && !options_.bound_item)) {
      throw std::logic_error("列表需要 key 和 item");
    }
    return [props = take_props(),
            source = source_,
            ref = std::move(ref_),
            options =
              std::make_shared<Options>(std::move(options_))](Widget &parent) mutable -> Widget * {
      if constexpr (!Lazy) {
        if (options->bound_item) {
          auto *bound = new detail::BoundRows<Item, Key>(parent, options);
          props.apply(*bound);
          bound->events().append(source.bind([bound](const auto &values) {
            bound->set_items(values);
          }));
          ref.assign(bound);
          return bound;
        }
      }
      using Rows = detail::ListRows<Item, Key, Lazy>;
      Widget *host = &parent;
      if constexpr (Lazy) {
        host = new detail::ListViewport(&parent);
      }
      auto *rows = new Rows(*host, options);
      if constexpr (!Lazy) {
        host = rows;
      }
      props.apply(*host);
      rows->events().append(source.bind([rows]<typename T0>(T0 &&values) {
        rows->set_items(std::forward<T0>(values));
      }));
      ref.assign(static_cast<Target *>(host));
      return host;
    };
  }

private:
  template <typename, bool, typename>
  friend class ListNode;
  detail::RefSlot<Target> ref_; // 控件回写目标
  Source source_;               // 列表数据
  Options options_;             // 构建选项
};

/**
 * 从可观察数据创建列表。
 * @param source 数据源
 */
template <Observable S>
auto ForEach(const S &source) {
  return ListNode<decltype(source.expression()), false>(source.expression());
}

/**
 * 从固定数据快照创建列表。
 * @param values 列表内容
 */
template <typename T>
auto ForEach(std::vector<T> values) {
  return ForEach(Property<std::vector<T>>(std::move(values)));
}

/**
 * 从可观察数据创建虚拟列表。
 * @param source 数据源
 */
template <Observable S>
auto LazyColumn(const S &source) {
  return ListNode<decltype(source.expression()), true>(source.expression());
}

/**
 * 从固定数据快照创建虚拟列表。
 * @param values 列表内容
 */
template <typename T>
auto LazyColumn(std::vector<T> values) {
  return LazyColumn(Property<std::vector<T>>(std::move(values)));
}

} // namespace yuri::ui::dsl
