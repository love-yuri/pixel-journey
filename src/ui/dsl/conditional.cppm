export module yuri.ui.dsl:conditional;

import std;
import :base;
import yuri.ui.core;
import yuri.ui.layout;

export namespace yuri::ui::dsl {

/**
 * 以响应式键区分同一位置的组件实例。键变化时用工厂重新构建组件，
 * 相同键保留组件内的 ref、滚动位置和已安装的绑定。
 */
template <Observable Source, typename Factory>
Create Keyed(const Source &source, Factory make) {
  using Key = typename Source::ValueType;
  return [expr = source.expression(), make = std::move(make)](Widget &parent) {
    auto *host = new Widget(&parent);
    host->set_layout(new layout::LayersLayout());
    host->events().append(
      expr.bind([host, make, old = std::optional<Key> {}, child = static_cast<Widget *>(nullptr)](
                  const Key &key
                ) mutable {
        if (old == key) {
          return;
        }
        old = key;
        if (child) {
          host->remove_widget(child);
        }
        child = mount_into(*host, make());
        host->set_flex(child->flex());
      })
    );
    return host;
  };
}

/** 值与其分支的延迟创建函数。 */
template <typename T>
struct CaseNode {
  T value;       // 匹配值
  Create create; // 分支工厂
};

/**
 * 声明一个分支。
 * @param value 匹配值
 * @param node 分支内容
 */
template <typename T, Buildable N>
CaseNode<T> Case(T value, N &&node) {
  return { std::move(value), detail::to_create(std::forward<N>(node)) };
}

/** 条件容器只测量当前分支，缓存的分支不参与布局。 */
template <typename Source>
class SwitchNode final : public NodeBase {
public:
  using Value = Source::ValueType;

  /**
   * 创建条件容器。
   * @param source 当前选择
   */
  explicit SwitchNode(Source source) : source_(std::move(source)) {
  }

  /**
   * 切换时保留已创建的分支。
   * @param value 是否缓存
   */
  SwitchNode &&keep_alive(const bool value = true) && {
    keep_alive_ = value;
    return std::move(*this);
  }

  /**
   * 按参数顺序添加分支。
   * @param cases 一组 Case
   */
  template <std::same_as<CaseNode<Value>>... Cases>
  SwitchNode &&operator()(Cases &&...cases) && {
    (cases_.push_back(std::move(cases)), ...);
    return std::move(*this);
  }

  /**
   * 设置条件为真时的分支。
   * @param node 子节点
   */
  template <Buildable N>
  SwitchNode &&then(N &&node) &&
    requires std::same_as<Value, bool>
  {
    return std::move(*this)(Case(true, std::forward<N>(node)));
  }

  /**
   * 设置条件为假时的分支。
   * @param node 子节点
   */
  template <Buildable N>
  SwitchNode &&otherwise(N &&node) &&
    requires std::same_as<Value, bool>
  {
    return std::move(*this)(Case(false, std::forward<N>(node)));
  }

  /** 每次挂载独立保存已创建的控件，分支工厂可共享。 */
  Create take() && {
    return [source = source_,
            props = take_props(),
            keep = keep_alive_,
            cases = std::make_shared<std::vector<CaseNode<Value>>>(std::move(cases_))](
             Widget &parent
           ) mutable {
      auto *host = new Widget(&parent);
      // 条件本身不引入主轴。让当前分支按照父容器分配的区域排版，避免 flex: 0 的滚动视口高度归零。
      host->set_layout(new layout::LayersLayout());
      props.apply(*host);
      host->events().append(source.bind(
        [cases, host, keep, active = cases->size(), pages = std::vector<Widget *>(cases->size())](
          const Value &value
        ) mutable {
          const auto it = std::ranges::find(*cases, value, &CaseNode<Value>::value);
          const auto index = static_cast<std::size_t>(it - cases->begin());
          host->set_collapsed(it == cases->end());
          if (index == active) {
            return;
          }
          if (active < pages.size()) {
            if (keep) {
              pages[active]->set_collapsed(true);
            } else {
              delete std::exchange(pages[active], nullptr);
            }
          }
          active = index;
          if (it == cases->end()) {
            return;
          }
          if (pages[index]) {
            pages[index]->set_collapsed(false);
          } else {
            pages[index] = it->create(*host);
          }
        }
      ));
      return host;
    };
  }

private:
  Source source_;                      // 当前分支来源
  bool keep_alive_ = false;            // 离开时是否保留状态
  std::vector<CaseNode<Value>> cases_; // 分支列表
};

/**
 * 创建多分支容器，默认销毁非活动分支。
 * @param source 状态属性或表达式
 */
template <Observable S>
auto Switch(const S &source) {
  return SwitchNode(source.expression());
}

/**
 * 按条件创建或销毁子树。
 * @param condition 布尔属性或表达式
 */
template <Observable S>
auto When(const S &condition) {
  return Switch(condition);
}

/**
 * When 的同义写法。
 * @param condition 布尔属性或表达式
 */
template <Observable S>
auto If(const S &condition) {
  return When(condition);
}

} // namespace yuri::ui::dsl
