//
// 2D 基础几何类型：点、尺寸、矩形、圆角矩形与仿射变换矩阵
//

export module yuri.graphics.types:geometry;

import std;

export namespace yuri::graphics {

/** 二维点坐标。 */
struct Point {
  float x = 0.0f; // 横坐标
  float y = 0.0f; // 纵坐标

  /** 构造指定坐标的点。 */
  [[nodiscard]] static constexpr Point make(const float px, const float py) noexcept {
    return Point { .x = px, .y = py };
  }

  /** 两个点逐分量相加。 */
  constexpr Point operator+(const Point &other) const noexcept {
    return Point { .x = x + other.x, .y = y + other.y };
  }

  /** 两个点逐分量相减。 */
  constexpr Point operator-(const Point &other) const noexcept {
    return Point { .x = x - other.x, .y = y - other.y };
  }

  /** 逐分量取反。 */
  constexpr Point operator-() const noexcept {
    return Point { .x = -x, .y = -y };
  }

  /**
   * 逐分量缩放。
   * @param factor 缩放系数
   */
  constexpr Point operator*(const float factor) const noexcept {
    return Point { .x = x * factor, .y = y * factor };
  }

  /** 设置坐标。 */
  constexpr void set(const float px, const float py) noexcept {
    x = px;
    y = py;
  }

  constexpr bool operator==(const Point &) const noexcept = default;
};

/** 二维尺寸。 */
struct Size {
  float width = 0.0f;  // 宽度
  float height = 0.0f; // 高度

  /** 构造空尺寸。 */
  [[nodiscard]] static constexpr Size make_empty() noexcept {
    return Size {};
  }

  /** 构造指定宽高的尺寸。 */
  [[nodiscard]] static constexpr Size make(const float w, const float h) noexcept {
    return Size { .width = w, .height = h };
  }

  /** 是否为空尺寸。 */
  [[nodiscard]] constexpr bool is_empty() const noexcept {
    return width <= 0.0f || height <= 0.0f;
  }

  /** 设置宽高。 */
  constexpr void set(const float w, const float h) noexcept {
    width = w;
    height = h;
  }

  constexpr bool operator==(const Size &) const noexcept = default;
};

/** 轴对齐二维矩形（左闭右开语义）。 */
struct Rect {
  float left = 0.0f;   // 左边界
  float top = 0.0f;    // 上边界
  float right = 0.0f;  // 右边界
  float bottom = 0.0f; // 下边界

  /** 构造空矩形。 */
  [[nodiscard]] static constexpr Rect make_empty() noexcept {
    return Rect {};
  }

  /** 从宽高构造位于原点的矩形。 */
  [[nodiscard]] static constexpr Rect make_wh(const float w, const float h) noexcept {
    return Rect { .left = 0.0f, .top = 0.0f, .right = w, .bottom = h };
  }

  /** 从起点和宽高构造矩形。 */
  [[nodiscard]] static constexpr Rect
  make_xywh(const float x, const float y, const float w, const float h) noexcept {
    return Rect { .left = x, .top = y, .right = x + w, .bottom = y + h };
  }

  /** 从四条边构造矩形。 */
  [[nodiscard]] static constexpr Rect
  make_ltrb(const float l, const float t, const float r, const float b) noexcept {
    return Rect { .left = l, .top = t, .right = r, .bottom = b };
  }

  /** 从尺寸构造位于原点的矩形。 */
  [[nodiscard]] static constexpr Rect make_size(const Size size) noexcept {
    return make_wh(size.width, size.height);
  }

  /** 左边界横坐标。 */
  [[nodiscard]] constexpr float x() const noexcept {
    return left;
  }

  /** 上边界纵坐标。 */
  [[nodiscard]] constexpr float y() const noexcept {
    return top;
  }

  /** 矩形宽度。 */
  [[nodiscard]] constexpr float width() const noexcept {
    return right - left;
  }

  /** 矩形高度。 */
  [[nodiscard]] constexpr float height() const noexcept {
    return bottom - top;
  }

  /** 中心点横坐标。 */
  [[nodiscard]] constexpr float center_x() const noexcept {
    return (left + right) * 0.5f;
  }

  /** 中心点纵坐标。 */
  [[nodiscard]] constexpr float center_y() const noexcept {
    return (top + bottom) * 0.5f;
  }

  /** 矩形面积是否为空。 */
  [[nodiscard]] constexpr bool is_empty() const noexcept {
    return left >= right || top >= bottom;
  }

  /**
   * 判断点是否位于矩形内（左闭右开、上闭下开）。
   * @param px 点横坐标
   * @param py 点纵坐标
   * @return 是否命中
   */
  [[nodiscard]] constexpr bool contains(const float px, const float py) const noexcept {
    return px >= left && px < right && py >= top && py < bottom;
  }

  /** 返回四边向内收缩后的矩形。 */
  [[nodiscard]] constexpr Rect make_inset(const float dx, const float dy) const noexcept {
    return Rect {
      .left = left + dx,
      .top = top + dy,
      .right = right - dx,
      .bottom = bottom - dy,
    };
  }

  /** 返回四边向外扩张后的矩形。 */
  [[nodiscard]] constexpr Rect make_outset(const float dx, const float dy) const noexcept {
    return make_inset(-dx, -dy);
  }

  /** 返回平移后的矩形。 */
  [[nodiscard]] constexpr Rect make_offset(const float dx, const float dy) const noexcept {
    return Rect {
      .left = left + dx,
      .top = top + dy,
      .right = right + dx,
      .bottom = bottom + dy,
    };
  }

  /** 返回与另一矩形的交集，无交集时为空矩形。 */
  [[nodiscard]] constexpr Rect intersect(const Rect &other) const noexcept {
    const float l = std::max(left, other.left);
    const float t = std::max(top, other.top);
    const float r = std::min(right, other.right);
    const float b = std::min(bottom, other.bottom);
    if (l >= r || t >= b) {
      return make_empty();
    }
    return make_ltrb(l, t, r, b);
  }

  constexpr bool operator==(const Rect &) const noexcept = default;
};

/** 圆角矩形（当前支持统一 X/Y 圆角半径）。 */
struct RRect {
  Rect rect {};    // 外包矩形
  float rx = 0.0f; // 水平圆角半径
  float ry = 0.0f; // 垂直圆角半径

  /** 由矩形和圆角半径构造圆角矩形。 */
  [[nodiscard]] static constexpr RRect
  make_rect_xy(const Rect &bounds, const float radius_x, const float radius_y) noexcept {
    return RRect {
      .rect = bounds,
      .rx = std::max(0.0f, radius_x),
      .ry = std::max(0.0f, radius_y),
    };
  }

  constexpr bool operator==(const RRect &) const noexcept = default;
};

/** 2D 仿射变换矩阵：x' = sx*x + kx*y + tx, y' = ky*x + sy*y + ty。 */
struct Matrix {
  float scale_x = 1.0f; // X 缩放分量
  float skew_x = 0.0f;  // X 错切分量
  float trans_x = 0.0f; // X 平移分量
  float skew_y = 0.0f;  // Y 错切分量
  float scale_y = 1.0f; // Y 缩放分量
  float trans_y = 0.0f; // Y 平移分量

  /** 构造单位矩阵。 */
  [[nodiscard]] static constexpr Matrix identity() noexcept {
    return Matrix {};
  }

  /** 构造平移矩阵。 */
  [[nodiscard]] static constexpr Matrix make_translate(const float dx, const float dy) noexcept {
    return Matrix { .trans_x = dx, .trans_y = dy };
  }

  /** 构造缩放矩阵。 */
  [[nodiscard]] static constexpr Matrix make_scale(const float sx, const float sy) noexcept {
    return Matrix { .scale_x = sx, .scale_y = sy };
  }

  /** 右乘平移变换（M = M * T(dx, dy)）。 */
  constexpr void pre_translate(const float dx, const float dy) noexcept {
    trans_x += scale_x * dx + skew_x * dy;
    trans_y += skew_y * dx + scale_y * dy;
  }

  /** 右乘缩放变换（M = M * S(sx, sy)）。 */
  constexpr void pre_scale(const float sx, const float sy) noexcept {
    scale_x *= sx;
    skew_y *= sx;
    skew_x *= sy;
    scale_y *= sy;
  }

  /** 是否仅为平移（无缩放与错切）。 */
  [[nodiscard]] constexpr bool is_translate() const noexcept {
    return scale_x == 1.0f && scale_y == 1.0f && skew_x == 0.0f && skew_y == 0.0f;
  }

  /** 获取 X 平移量。 */
  [[nodiscard]] constexpr float translate_x() const noexcept {
    return trans_x;
  }

  /** 获取 Y 平移量。 */
  [[nodiscard]] constexpr float translate_y() const noexcept {
    return trans_y;
  }

  /**
   * 右乘另一个矩阵（M = M * other）。
   * @param other 右乘的矩阵
   */
  constexpr void pre_concat(const Matrix &other) noexcept {
    const float next_scale_x = scale_x * other.scale_x + skew_x * other.skew_y;
    const float next_skew_x = scale_x * other.skew_x + skew_x * other.scale_y;
    const float next_trans_x = scale_x * other.trans_x + skew_x * other.trans_y + trans_x;
    const float next_skew_y = skew_y * other.scale_x + scale_y * other.skew_y;
    const float next_scale_y = skew_y * other.skew_x + scale_y * other.scale_y;
    const float next_trans_y = skew_y * other.trans_x + scale_y * other.trans_y + trans_y;
    scale_x = next_scale_x;
    skew_x = next_skew_x;
    trans_x = next_trans_x;
    skew_y = next_skew_y;
    scale_y = next_scale_y;
    trans_y = next_trans_y;
  }

  /**
   * 构造绕原点旋转的矩阵；在 y 轴向下的屏幕坐标中，正角度表现为顺时针。
   * @param degrees 旋转角度
   */
  [[nodiscard]] static Matrix make_rotate(const float degrees) noexcept {
    const float rad = degrees * 0.017453292519943295f;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    return Matrix { .scale_x = c, .skew_x = -s, .skew_y = s, .scale_y = c };
  }

  /** 是否只包含轴对齐的缩放、翻转与平移（含 90 度整数倍旋转）。 */
  [[nodiscard]] constexpr bool is_axis_aligned() const noexcept {
    return (skew_x == 0.0f && skew_y == 0.0f) || (scale_x == 0.0f && scale_y == 0.0f);
  }

  /** 是否为相似变换，即两列等长且相互正交的等比缩放、旋转或翻转。 */
  [[nodiscard]] inline bool is_similarity() const noexcept {
    const float len0 = scale_x * scale_x + skew_y * skew_y;
    const float len1 = skew_x * skew_x + scale_y * scale_y;
    if (len0 < 1e-8f || len1 < 1e-8f) {
      return false;
    }
    const float dot = scale_x * skew_x + skew_y * scale_y;
    return std::abs(len0 - len1) <= 1e-4f * (len0 + len1) && std::abs(dot) <= 1e-4f * (len0 + len1);
  }

  /** 等比缩放因子，取行列式绝对值的平方根。 */
  [[nodiscard]] inline float uniform_scale() const noexcept {
    return std::sqrt(std::abs(scale_x * scale_y - skew_x * skew_y));
  }

  /**
   * 只变换方向向量，不应用平移。
   * @param dx 横向分量
   * @param dy 纵向分量
   * @return 变换后的方向
   */
  [[nodiscard]] constexpr Point map_vector(const float dx, const float dy) const noexcept {
    return Point { .x = scale_x * dx + skew_x * dy, .y = skew_y * dx + scale_y * dy };
  }

  /** 变换二维点。 */
  [[nodiscard]] constexpr Point map_point(const float px, const float py) const noexcept {
    return Point {
      .x = scale_x * px + skew_x * py + trans_x,
      .y = skew_y * px + scale_y * py + trans_y,
    };
  }

  /** 变换轴对齐矩形并计算轴对齐包围盒。 */
  [[nodiscard]] constexpr Rect map_rect(const Rect &r) const noexcept {
    if (skew_x == 0.0f && skew_y == 0.0f) {
      const float x0 = scale_x * r.left + trans_x;
      const float x1 = scale_x * r.right + trans_x;
      const float y0 = scale_y * r.top + trans_y;
      const float y1 = scale_y * r.bottom + trans_y;
      return Rect::make_ltrb(
        std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1)
      );
    }
    const auto p0 = map_point(r.left, r.top);
    const auto p1 = map_point(r.right, r.top);
    const auto p2 = map_point(r.left, r.bottom);
    const auto p3 = map_point(r.right, r.bottom);
    return Rect::make_ltrb(
      std::min({ p0.x, p1.x, p2.x, p3.x }),
      std::min({ p0.y, p1.y, p2.y, p3.y }),
      std::max({ p0.x, p1.x, p2.x, p3.x }),
      std::max({ p0.y, p1.y, p2.y, p3.y })
    );
  }
};

} // namespace yuri::graphics
