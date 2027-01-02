export module yuri.ui.components:navigation_view;

import std;
import yuri.ui.core;
import :border;
import :button;
import :page_view;
import :splitter;

export namespace yuri::ui::components {

/** 将可调宽度的侧栏、导航按钮和页面容器组合为一个控件。 */
class NavigationView : public Splitter {
public:
  /**
   * 创建双栏导航容器，侧栏内容的布局由调用方设置。
   * @param parent 父控件
   */
  explicit NavigationView(Widget *parent = nullptr);

  /** 获取侧栏背景与内边距容器。 */
  [[nodiscard]] Border &sidebar() const noexcept {
    return *sidebar_;
  }

  /** 获取可布置导航按钮和其他控件的侧栏内容。 */
  [[nodiscard]] Widget &navigation() const noexcept {
    return *navigation_;
  }

  /** 获取页面容器，用于创建页面、主动切换或监听页面变更。 */
  [[nodiscard]] PageView &pages() const noexcept {
    return *pages_;
  }

  /**
   * 注册页面并连接导航按钮的点击事件。
   * @param id 页面唯一标识
   * @param page 以 pages() 为父控件创建的页面
   * @param button 以 navigation() 为父控件创建、随侧栏销毁的导航按钮
   * @return 注册成功时返回 true
   */
  bool add_page(std::string_view id, Widget &page, Button &button);

private:
  /** 导航按钮与页面之间的稳定信号连接。 */
  struct Link {
    PageView &pages;      // 页面容器
    std::string id;       // 目标页面标识
    const Button *button; // 已关联的导航按钮

    /** 显示关联的页面。 */
    void activate() const;
  };

  Border *sidebar_;       // 侧栏边框容器
  Widget *navigation_;    // 侧栏内容
  PageView *pages_;       // 页面容器
  std::list<Link> links_; // 导航按钮的信号连接
};

NavigationView::NavigationView(Widget *parent) :
  Splitter(parent), sidebar_(new Border(this)), navigation_(new Widget(sidebar_)),
  pages_(new PageView(this)) {
}

bool NavigationView::add_page(const std::string_view id, Widget &page, Button &button) {
  const auto &children = navigation_->children();
  if (std::ranges::find(children, &button) == children.end()) {
    return false;
  }
  if (std::ranges::find(links_, &button, &Link::button) != links_.end()) {
    return false;
  }
  if (!pages_->add_page(id, page)) {
    return false;
  }
  auto &link = links_.emplace_back(*pages_, std::string(id), &button);
  connect<&Link::activate>(button.clicked, &link);
  return true;
}

void NavigationView::Link::activate() const {
  pages.show_page(id);
}

} // namespace yuri::ui::components
