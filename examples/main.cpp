import yuri.ui;
import yuri.application;
import yuri.log;

using namespace yuri;

using namespace yuri::ui;
using namespace yuri::ui::components;
using namespace yuri::ui::layout;

void create_left_widget(Splitter *splitter) {
  const auto border = new Border(splitter);
  const auto widget = new Widget(border);
  const auto layout = new VBoxLayout();

  border->set_padding(10);
  widget->set_layout(layout);
  layout->set_spacing(10);

  static_cast<void>(new Button("首页", widget));

  const auto centered = new Button("-------- 首页 --------", widget);
  centered->set_vertical_alignment(VerticalAlignment::Center);
  centered->set_horizontal_alignment(HorizontalAlignment::Center);

  static_cast<void>(new Button("首页", widget));

  // 通知到时间后由后台定时器投递任务来移除，演示其他线程的任务能唤醒空闲的事件循环
  const auto notify = new Button("弹出通知", widget);
  notify->connect(notify->clicked, [] {
    notification::success("空闲时事件循环阻塞、不绘制任何帧；这条通知到时间后自己消失");
  });
}

void create_right_widget(Splitter *splitter) {
  const auto widget = new Widget(splitter);
  const auto layout = new VBoxLayout();

  widget->set_layout(layout);
}

/**
 * 打开演示窗口。
 * @param app 已连接平台的应用
 */
void run_demo(const Application &app) {
  Window window(1080, 720, "Pixel Journey");
  auto &content = window.content();
  content.set_layout(new HBoxLayout());

  const auto splitter = new Splitter(&content);
  splitter->set_min_left_width(300);

  // 创建左侧界面
  create_left_widget(splitter);

  // 创建右侧界面
  create_right_widget(splitter);

  // 通知容器是窗口的覆盖层，绘制在整棵控件树之上
  window.add_overlay(new NotificationContainer());

  window.show();
  app.run();
}

/** 启动控件演示。 */
int main() {
  Application::create(run_demo);
  return 0;
}
