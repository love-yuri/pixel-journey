
import yuri.ui;
import yuri.glfw;
import yuri.application;
import yuri.skia;
import yuri.log;

using namespace ui;
using namespace ui::components;
using namespace skia;
using namespace glfw;
using namespace ui::layout;

static void create_left_widget(Splitter* splitter) {
  const auto border = new Border(splitter);
  const auto widget = new Widget(border);
  const auto layout = new VBoxLayout();

  border->set_padding(10);
  widget->set_layout(layout);
  layout->set_spacing(10);

  auto button = new Button("首页", widget);

  button = new Button("-------- 首页 --------", widget);
  button->set_vertical_alignment(VerticalAlignment::Center);
  button->set_horizontal_alignment(HorizontalAlignment::Center);

  button = new Button("首页", widget);
}

static void create_right_widget(Splitter* splitter) {
  const auto widget = new Widget(splitter);
  const auto layout = new VBoxLayout();

  widget->set_layout(layout);
}

/** 打开窗口，演示控件树与事件循环。 */
int main() {
  Application::init();
  Window window(1080, 720, "Pixel Journey");
  window.set_layout(new HBoxLayout());

  const auto splitter = new Splitter(&window);
  splitter->set_min_left_width(300);

  // 创建左侧界面
  create_left_widget(splitter);

  // 创建右侧界面
  create_right_widget(splitter);

  window.show();
  Application::instance()->add(&window);
  Application::exec();
}
