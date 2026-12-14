//
// 2D 矢量路径与构造器（支持直线、二次与三次贝塞尔曲线的多个子路径）
//

export module yuri.graphics.types:path;

import :geometry;
import std;

export namespace yuri::graphics {

/** 路径指令动词。 */
enum class PathVerb : std::uint8_t {
  Move,  // 移动到新子路径起点，占用 1 个点
  Line,  // 直线连接到指定点，占用 1 个点
  Quad,  // 二次贝塞尔曲线，依次占用控制点和结束点共 2 个点
  Cubic, // 三次贝塞尔曲线，依次占用两个控制点和结束点共 3 个点
  Close, // 闭合当前子路径，不占用点
};

/** 不可变 2D 矢量路径数据，由动词序列和点序列组成。 */
class Path {
public:
  Path() = default;

  /** 获取全部路径动词。 */
  [[nodiscard]] inline const std::vector<PathVerb> &verbs() const noexcept {
    return verbs_;
  }

  /** 获取全部路径控制点。 */
  [[nodiscard]] inline const std::vector<Point> &points() const noexcept {
    return points_;
  }

  /** 获取可写的动词列表，供复制或变换路径使用。 */
  [[nodiscard]] std::vector<PathVerb> &verbs() noexcept {
    return verbs_;
  }

  /** 获取可写的控制点列表，供复制或变换路径使用。 */
  [[nodiscard]] std::vector<Point> &points() noexcept {
    return points_;
  }

  /** 路径是否为空。 */
  [[nodiscard]] inline bool empty() const noexcept {
    return verbs_.empty();
  }

  /** 获取包含全部控制点的轴对齐包围盒，路径为空时返回空矩形。 */
  [[nodiscard]] Rect bounds() const noexcept;

private:
  friend class PathBuilder;

  std::vector<PathVerb> verbs_; // 动词列表
  std::vector<Point> points_;   // 顶点列表
};

/** 路径增量构造器。 */
class PathBuilder {
public:
  /** 移动到新子路径起点。 */
  inline PathBuilder &move_to(const float x, const float y) {
    return push(PathVerb::Move, x, y);
  }

  /** 直线连接到指定点。 */
  inline PathBuilder &line_to(const float x, const float y) {
    return push(PathVerb::Line, x, y);
  }

  /**
   * 追加一段二次贝塞尔曲线。
   * @param control_x 控制点横坐标
   * @param control_y 控制点纵坐标
   * @param x 结束点横坐标
   * @param y 结束点纵坐标
   */
  PathBuilder &quad_to(const float control_x, const float control_y, const float x, const float y) {
    path_.verbs_.push_back(PathVerb::Quad);
    path_.points_.push_back(Point::make(control_x, control_y));
    add_point(x, y);
    return *this;
  }

  /**
   * 追加一段三次贝塞尔曲线。
   * @param control_1_x 第一个控制点横坐标
   * @param control_1_y 第一个控制点纵坐标
   * @param control_2_x 第二个控制点横坐标
   * @param control_2_y 第二个控制点纵坐标
   * @param x 结束点横坐标
   * @param y 结束点纵坐标
   */
  PathBuilder &cubic_to(
    const float control_1_x,
    const float control_1_y,
    const float control_2_x,
    const float control_2_y,
    const float x,
    const float y
  ) {
    path_.verbs_.push_back(PathVerb::Cubic);
    path_.points_.push_back(Point::make(control_1_x, control_1_y));
    path_.points_.push_back(Point::make(control_2_x, control_2_y));
    add_point(x, y);
    return *this;
  }

  /** 闭合当前子路径。 */
  PathBuilder &close() {
    path_.verbs_.push_back(PathVerb::Close);
    return *this;
  }

  /** 移出构建完成的路径并重置构造器。 */
  [[nodiscard]] Path detach() {
    Path result = std::move(path_);
    path_ = Path {};
    return result;
  }

private:
  /**
   * 追加一个带单个点的动词。
   * @param verb 追加的动词
   * @param x 点横坐标
   * @param y 点纵坐标
   */
  PathBuilder &push(const PathVerb verb, const float x, const float y) {
    path_.verbs_.push_back(verb);
    add_point(x, y);
    return *this;
  }

  /** 只追加一个点，用于曲线的控制点和结束点。 */
  void add_point(const float x, const float y) {
    path_.points_.push_back(Point::make(x, y));
  }

  Path path_ {}; // 构造中的路径
};

Rect Path::bounds() const noexcept {
  if (points_.empty()) {
    return Rect::make_empty();
  }
  Rect box = Rect::make_xywh(points_.front().x, points_.front().y, 0.0f, 0.0f);
  for (const auto &point : points_) {
    box.left = std::min(box.left, point.x);
    box.top = std::min(box.top, point.y);
    box.right = std::max(box.right, point.x);
    box.bottom = std::max(box.bottom, point.y);
  }
  return box;
}

} // namespace yuri::graphics
