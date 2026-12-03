export module yuri.ui.widgets:themed;

import std;
import yuri.core;
import yuri.ui.theme;

export namespace ui::widgets {

/** 样式来源标记。 */
enum class StyleSource : unsigned char {
  Themed, // 来自主主题生成
  Custom, // 来自 set_style 的自定义快照
};

/**
 * CRTP 主题化控件的公共样式管理混入。
 * 派生类需要提供 Style make_style(const Theme &) 与 void on_style_changed()，
 * 并在手动设置样式属性时调用 mark_custom() 退出主题跟随。
 * @tparam Derived 派生控件类型
 * @tparam Style 样式快照类型
 */
template <typename Derived, typename Style>
class Themed {
public:
  /**
   * 应用自定义样式快照，样式来源切换为 Custom。
   * @param style 样式快照
   */
  void set_style(const Style &style) {
    style_ = style;
    source_ = StyleSource::Custom;
    derived().on_style_changed();
  }

  /**
   * 设置样式覆盖回调并按主题重建样式。
   * @param callback 覆盖回调，接收待调整样式与当前主题
   */
  void set_style_override(std::function<void(Style &, const theme::Theme &)> callback) {
    override_ = std::move(callback);
    source_ = StyleSource::Themed;
    restyle();
  }

protected:
  /** 创建混入并订阅主题变更。 */
  Themed() {
    theme_conn_ =
      theme::theme_changed().connect([this](const theme::Theme &) {
        on_theme_changed();
      });
  }

  Style style_ {};                                              // 样式快照
  StyleSource source_ = StyleSource::Themed;                    // 样式来源
  std::function<void(Style &, const theme::Theme &)> override_; // 样式覆盖回调

  /** 按当前主题重建样式快照并通知控件。 */
  void restyle() {
    style_ = derived().make_style(theme::theme());
    if (override_) {
      override_(style_, theme::theme());
    }
    derived().on_style_changed();
  }

  /** 主题变更时重建样式，Custom 来源保持不变。 */
  void on_theme_changed() {
    if (source_ == StyleSource::Custom) {
      return;
    }
    restyle();
  }

  /** 标记手动样式调整，样式来源切换为 Custom。 */
  void mark_custom() {
    source_ = StyleSource::Custom;
  }

private:
  /** 获取派生类引用。 */
  [[nodiscard]] Derived &derived() {
    return static_cast<Derived &>(*this);
  }

  Connection theme_conn_; // 主题订阅连接，最后析构
};

} // namespace ui::widgets
