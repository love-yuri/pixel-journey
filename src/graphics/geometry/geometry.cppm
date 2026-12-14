//
// 矢量几何处理：曲线展平、描边展开与带抗锯齿边距的三角化（画布与 SVG 共用）
//

export module yuri.graphics.geometry;

import yuri.graphics.types;
import std;

export namespace yuri::graphics::geometry {

/** 非边界边的边距取值，使片元覆盖率恒为 1。 */
constexpr float kInsideEdge = -1.0e4f; // 内部接缝边的边距

/**
 * 与片段顶点相邻的两条描边轮廓边，用于计算顶点的抗锯齿外扩方向。
 * 方向向量取“描边内部在其左侧”的朝向，零向量表示该侧没有轮廓边。
 * 相邻片段共享的顶点在两个片段中取值相同，外扩后片段之间因此既无缝隙也不重叠。
 */
struct RimEdge {
  Point incoming {}; // 进入该顶点的轮廓边
  Point outgoing {}; // 离开该顶点的轮廓边
};

/**
 * 不属于本轮廓、但与本轮廓外扩区域相邻的描边轮廓边，参与本轮廓全部三角形的抗锯齿。
 * 方向向量取“描边内部在其左侧”的朝向。
 */
struct ExtraEdge {
  Point origin {};    // 边上的一点
  Point direction {}; // 边的方向
};

/** 一条连续轮廓，曲线已展平为折线。 */
struct Contour {
  std::vector<Point> points; // 轮廓顶点
  std::vector<std::uint8_t>
    boundary; // 与顶点等长：从该顶点出发的边是否为需要抗锯齿的轮廓边，为空表示全部是
  std::vector<RimEdge>
    rim; // 与顶点等长的外扩依据，为空表示相邻轮廓边都属于本轮廓，按自身的外法线外扩
  std::vector<ExtraEdge> extra; // 相邻片段的轮廓边，例如拐角片段顶点两侧的内侧长边
  bool closed = false;          // 是否闭合
};

/** 描边参数。 */
struct StrokeOptions {
  float width = 1.0f;                  // 线宽（像素）
  StrokeCap cap = StrokeCap::Butt;     // 端点样式
  StrokeJoin join = StrokeJoin::Miter; // 拐角样式
  float miter_limit = 4.0f;            // 尖角连接的最大斜切比
};

/** 填充三角形的顶点，边距供片元着色器做解析抗锯齿。 */
struct FillVertex {
  float x = 0.0f;          // 顶点横坐标
  float y = 0.0f;          // 顶点纵坐标
  std::uint32_t color = 0; // 打包 0xAARRGGBB 颜色
  // 本顶点处各条轮廓边距函数的取值，按路径顺序排列，未使用的槽位取 kInsideEdge
  float edge[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
};

/**
 * 把路径中的曲线按容差展平为折线轮廓。
 * @param path 待展平的路径
 * @param tolerance 曲线与折线的最大偏差
 * @return 展平后的轮廓，顺序与子路径一致
 */
std::vector<Contour> flatten_path(const Path &path, float tolerance);

/**
 * 把一条折线轮廓按描边参数展开为一组互不重叠的凸多边形片段：线段矩形、拐角的外侧扇形与内侧风筝、端盖。
 * 片段之间只共享标记为内部接缝的边，半透明描边在拐角处不会叠加变深。
 * 每个片段顶点都带有外扩依据：相邻片段共享的顶点取到同一对描边轮廓边，外扩后片段之间恰好拼合。
 * @param contour 已展平的轮廓
 * @param options 描边参数
 * @param tolerance 圆弧与折线的最大偏差
 * @return 描边区域的闭合片段，线宽不大于零时为空
 */
std::vector<Contour>
stroke_contour(const Contour &contour, const StrokeOptions &options, float tolerance);

/**
 * 把一组轮廓当作闭合多边形逐个三角化，顶点经矩阵变换后输出。
 * 各多边形之间不做孔洞或奇偶处理，重叠部分会被重复填充。
 * @param contours 闭合多边形轮廓
 * @param color 填充颜色
 * @param matrix 轮廓坐标到目标坐标的变换
 * @param out 输出的三角形顶点
 */
void tessellate_fill(
  const std::span<const Contour> contours,
  const Color color,
  const Matrix &matrix,
  std::vector<FillVertex> &out
);

} // namespace yuri::graphics::geometry

namespace yuri::graphics::geometry {

namespace {

constexpr float kDegenerate = 1.0e-10f; // 判定重合点的距离平方阈值

/** 计算两点距离的平方。 */
float distance_squared(const Point a, const Point b) noexcept {
  const float dx = a.x - b.x;
  const float dy = a.y - b.y;
  return dx * dx + dy * dy;
}

/** 返回向量的单位化结果，零向量返回原样。 */
Point normalized(const Point v) noexcept {
  const float len = std::sqrt(v.x * v.x + v.y * v.y);
  return len > 1.0e-9f ? Point { .x = v.x / len, .y = v.y / len } : Point {};
}

/** 返回方向向量左侧（数学坐标逆时针 90 度）的单位法线。 */
Point left_normal(const Point dir) noexcept {
  return Point { .x = -dir.y, .y = dir.x };
}

/**
 * 按容差估计贝塞尔曲线需要的段数，偏差随段数平方缩小。
 * @param flatness 控制点相对弦的最大偏差
 * @param tolerance 允许偏差
 * @param limit 段数上限
 * @return 段数
 */
int segment_count(const float flatness, const float tolerance, const int limit) noexcept {
  if (flatness <= tolerance) {
    return 1;
  }
  const float estimate = std::sqrt(flatness / tolerance);
  return std::clamp(static_cast<int>(std::ceil(estimate)), 1, limit);
}

/** 向输出追加一段二次贝塞尔曲线的采样点（不含起点）。 */
void append_quad_bezier(
  const Point p0,
  const Point control,
  const Point p1,
  const float tolerance,
  std::vector<Point> &out
) {
  const Point middle { .x = (p0.x + p1.x) * 0.5f, .y = (p0.y + p1.y) * 0.5f };
  const int count = segment_count(std::sqrt(distance_squared(control, middle)), tolerance, 64);
  for (int k = 1; k <= count; ++k) {
    const float t = static_cast<float>(k) / static_cast<float>(count);
    const float u = 1.0f - t;
    out.push_back(
      Point { .x = u * u * p0.x + 2.0f * u * t * control.x + t * t * p1.x,
              .y = u * u * p0.y + 2.0f * u * t * control.y + t * t * p1.y }
    );
  }
}

/** 向输出追加一段三次贝塞尔曲线的采样点（不含起点）。 */
void append_cubic_bezier(
  const Point p0,
  const Point control_1,
  const Point control_2,
  const Point p1,
  const float tolerance,
  std::vector<Point> &out
) {
  // 控制多边形相对弦的最大偏差上界
  const float d1x = 3.0f * control_1.x - 2.0f * p0.x - p1.x;
  const float d1y = 3.0f * control_1.y - 2.0f * p0.y - p1.y;
  const float d2x = 3.0f * control_2.x - 2.0f * p1.x - p0.x;
  const float d2y = 3.0f * control_2.y - 2.0f * p1.y - p0.y;
  const float flatness =
    std::max(std::sqrt(d1x * d1x + d1y * d1y), std::sqrt(d2x * d2x + d2y * d2y)) * 0.25f;
  const int count = segment_count(flatness, tolerance, 128);
  for (int k = 1; k <= count; ++k) {
    const float t = static_cast<float>(k) / static_cast<float>(count);
    const float u = 1.0f - t;
    const float a = u * u * u;
    const float b = 3.0f * u * u * t;
    const float c = 3.0f * u * t * t;
    const float d = t * t * t;
    out.push_back(
      Point { .x = a * p0.x + b * control_1.x + c * control_2.x + d * p1.x,
              .y = a * p0.y + b * control_1.y + c * control_2.y + d * p1.y }
    );
  }
}

/**
 * 绕圆心追加一段圆弧（不含起点，含终点）。
 * @param center 圆心
 * @param from 起点相对圆心的方向
 * @param to 终点相对圆心的方向
 * @param sweep 旋转方向，正值为数学坐标逆时针
 * @param radius 半径
 * @param tolerance 圆弧与折线的最大偏差
 * @param out 输出的点
 */
void append_arc(
  const Point center,
  const Point from,
  const Point to,
  const float sweep,
  const float radius,
  const float tolerance,
  std::vector<Point> &out
) {
  constexpr float kPi = std::numbers::pi_v<float>; // 圆周率
  const float start = std::atan2(from.y, from.x);
  const float finish = std::atan2(to.y, to.x);
  float delta = std::remainder(finish - start, 2.0f * kPi);
  if (sweep > 0.0f && delta < 0.0f) {
    delta += 2.0f * kPi;
  } else if (sweep < 0.0f && delta > 0.0f) {
    delta -= 2.0f * kPi;
  }
  if (std::abs(delta) < 1.0e-5f) {
    return;
  }
  // 相邻采样点到真实圆弧的弦高不超过容差
  const float step =
    radius > tolerance ?
      std::clamp(
        2.0f * std::acos(std::clamp(1.0f - tolerance / radius, -1.0f, 1.0f)), 0.12f, 1.2f
      ) :
      1.2f;
  const int count = std::max(1, static_cast<int>(std::ceil(std::abs(delta) / step)));
  for (int k = 1; k <= count; ++k) {
    const float angle = start + delta * static_cast<float>(k) / static_cast<float>(count);
    out.push_back(
      Point { .x = center.x + std::cos(angle) * radius, .y = center.y + std::sin(angle) * radius }
    );
  }
}

} // namespace

std::vector<Contour> flatten_path(const Path &path, const float tolerance) {
  const float tol = std::max(tolerance, 0.01f);
  std::vector<Contour> contours;
  const auto &verbs = path.verbs();
  const auto &pts = path.points();
  std::size_t index = 0;

  // 闭合后的下一条线段或曲线从子路径起点重新开始
  const auto ensure_open = [&]() {
    auto &active = contours.back();
    if (active.closed) {
      const Point start = active.points.front();
      contours.push_back(Contour { .points = { start }, .closed = false });
    }
  };
  for (const auto verb : verbs) {
    switch (verb) {
      case PathVerb::Move:
        if (index < pts.size()) {
          contours.push_back(Contour { .points = { pts[index++] }, .closed = false });
        }
        break;
      case PathVerb::Line:
        if (index < pts.size()) {
          if (contours.empty()) {
            contours.push_back(Contour { .points = { Point {} }, .closed = false });
          }
          ensure_open();
          contours.back().points.push_back(pts[index++]);
        }
        break;
      case PathVerb::Quad:
        if (index + 1 < pts.size()) {
          if (contours.empty()) {
            contours.push_back(Contour { .points = { Point {} }, .closed = false });
          }
          ensure_open();
          auto &sink = contours.back().points;
          append_quad_bezier(sink.back(), pts[index], pts[index + 1], tol, sink);
          index += 2;
        }
        break;
      case PathVerb::Cubic:
        if (index + 2 < pts.size()) {
          if (contours.empty()) {
            contours.push_back(Contour { .points = { Point {} }, .closed = false });
          }
          ensure_open();
          auto &sink = contours.back().points;
          append_cubic_bezier(sink.back(), pts[index], pts[index + 1], pts[index + 2], tol, sink);
          index += 3;
        }
        break;
      case PathVerb::Close:
        if (!contours.empty()) {
          contours.back().closed = true;
        }
        break;
    }
  }
  return contours;
}

std::vector<Contour>
stroke_contour(const Contour &contour, const StrokeOptions &options, const float tolerance) {
  const float half = options.width * 0.5f;
  if (half <= 0.0f || contour.points.empty()) {
    return {};
  }

  // 去掉重复点
  std::vector<Point> p;
  p.reserve(contour.points.size());
  for (const auto &point : contour.points) {
    if (p.empty() || distance_squared(point, p.back()) > kDegenerate) {
      p.push_back(point);
    }
  }
  // 闭合轮廓的末点常与起点重合（例如首尾相接的贝塞尔圆），保留会多出一条零长度的闭合段
  if (contour.closed && p.size() > 1 && distance_squared(p.front(), p.back()) <= kDegenerate) {
    p.pop_back();
  }

  std::vector<Contour> pieces; // 描边片段
  // 各片段若只按自身轮廓边外扩，共享顶点在两个片段中的位移并不相同（线段矩形的角点沿长边法线外扩，
  // 相邻拐角扇形的同一顶点沿圆弧弦的法线外扩），外扩后片段之间会留下零点几像素的缝隙或重叠。
  // 因此由描边器统一给出每个顶点相邻的轮廓边，共享顶点在所有片段中取到同一对边，外扩后恰好拼合。
  // 轮廓边的方向取“描边内部在其左侧”的朝向
  const auto facing = [](const Point direction, const Point inside) {
    const float left = -direction.y * inside.x + direction.x * inside.y;
    return left > 0.0f ? direction : Point { .x = -direction.x, .y = -direction.y };
  };
  // 计算一段轮廓链上各顶点的外扩依据。链是描边轮廓上的一段折线，center 是它围着的路径点；
  // 链首尾还与线段矩形的长边相接，这两条长边直接沿用传入的依据
  const auto chain_rims =
    [&](
      const std::vector<Point> &chain, const Point center, const RimEdge &first, const RimEdge &last
    ) {
      std::vector<RimEdge> rims(chain.size());
      for (std::size_t k = 0; k < chain.size(); ++k) {
        const Point inside { .x = center.x - chain[k].x, .y = center.y - chain[k].y };
        rims[k] = RimEdge {
          .incoming = k == 0 ? first.incoming : facing(chain[k] - chain[k - 1], inside),
          .outgoing =
            k + 1 == chain.size() ? last.outgoing : facing(chain[k + 1] - chain[k], inside),
        };
      }
      return rims;
    };
  // 追加一个片段，flags、rims 与顶点一一对应；extra 是相邻片段的轮廓边
  const auto add =
    [&](
      const std::vector<Point> &points,
      const std::vector<std::uint8_t> &flags,
      const std::vector<RimEdge> &rims,
      const std::vector<ExtraEdge> &extra = {}
    ) {
      pieces.push_back(
        Contour {
          .points = points,
          .boundary = flags,
          .rim = rims,
          .extra = extra,
          .closed = true,
        }
      );
    };
  // 追加一个全部边都是自身轮廓边的片段，按自身的外法线外扩
  const auto add_own =
    [&](const std::vector<Point> &points, const std::vector<std::uint8_t> &flags) {
      add(points, flags, {});
    };
  // 追加一个扇形：以 apex 为顶点，轮廓链从 from 绕 center 到 to；顶点到链两端的直边是接缝
  const auto add_fan =
    [&](
      const Point apex,
      const Point center,
      const Point from,
      const Point to,
      const float sweep,
      const RimEdge &from_rim,
      const RimEdge &to_rim
    ) {
      std::vector<Point> chain { from };
      append_arc(center, from - center, to - center, sweep, half, tolerance, chain);
      const auto rims = chain_rims(chain, center, from_rim, to_rim);
      std::vector<Point> points { apex };
      points.insert(points.end(), chain.begin(), chain.end());
      std::vector<std::uint8_t> flags(points.size(), 1);
      flags.front() = 0;
      flags.back() = 0;
      std::vector<RimEdge> all { RimEdge {} };
      all.insert(all.end(), rims.begin(), rims.end());
      add(points, flags, all);
    };

  if (p.size() == 1) {
    // 单点：按端点样式画圆点或方点
    const Point c = p.front();
    const Point top { .x = c.x, .y = c.y - half };
    const Point bottom { .x = c.x, .y = c.y + half };
    if (options.cap == StrokeCap::Round) {
      // 整圆由左右两个半圆拼成，圆心处的顶点在描边内部，不外扩
      const RimEdge none {};
      add_fan(c, c, bottom, top, 1.0f, none, none);
      add_fan(c, c, top, bottom, 1.0f, none, none);
    } else if (options.cap == StrokeCap::Square) {
      add_own(
        { c + Point { .x = half, .y = -half },
          c + Point { .x = half, .y = half },
          c + Point { .x = -half, .y = half },
          c + Point { .x = -half, .y = -half } },
        { 1, 1, 1, 1 }
      );
    }
    return pieces;
  }

  const bool closed = contour.closed && p.size() >= 3;
  const std::size_t count = p.size();
  const std::size_t segments = closed ? count : count - 1;
  std::vector<Point> dirs(segments);
  std::vector<Point> normals(segments);
  for (std::size_t i = 0; i < segments; ++i) {
    dirs[i] = normalized(p[(i + 1) % count] - p[i]);
    normals[i] = left_normal(dirs[i]);
  }

  // 长边的方向：side 为 +1 取行进方向左侧的长边，-1 取右侧
  const auto long_edge = [&](const std::size_t segment, const float side) {
    return facing(dirs[segment], normals[segment] * -side);
  };

  // 线段矩形的四个角点及其外扩依据：start_/end_ 在线段的起点/终点一侧，_left/_right
  // 在行进方向的左侧/右侧
  std::vector<Point> start_left(count);
  std::vector<Point> start_right(count);
  std::vector<Point> end_left(count);
  std::vector<Point> end_right(count);
  std::vector<RimEdge> start_left_rim(count);
  std::vector<RimEdge> start_right_rim(count);
  std::vector<RimEdge> end_left_rim(count);
  std::vector<RimEdge> end_right_rim(count);
  std::vector<Point> corner(count);        // 拐角的内侧斜接点
  std::vector<RimEdge> corner_edge(count); // 内侧斜接点相邻的两条内侧长边，为零表示该顶点不外扩
  std::vector<std::uint8_t> corner_left(count); // 内侧斜接点是否落在角点 _left 上

  // 拐角外侧与端盖的连接片段：以 apex 为顶点，轮廓链从首到尾都是轮廓边，顶点到链两端的直边是接缝
  struct Join {
    std::vector<Point> chain;     // 轮廓链上的点
    std::vector<RimEdge> rims;    // 与链上的点一一对应的外扩依据
    Point apex {};                // 片段的顶点，内侧斜接点或路径上的点
    std::size_t vertex = 0;       // 拐角在 p 中的下标
    bool on_path = false;         // 顶点是否在路径上（折返处与圆头端盖的半圆），此时顶点在描边内部
    std::vector<ExtraEdge> extra; // 顶点两侧的内侧长边，在路径上的顶点没有
    float turn = 0.0f;            // 拐角的转向，正值为左转
    bool round = false;           // 圆弧连接；否则链是尖角或斜切
  };

  std::vector<Join> joins;

  const bool capped = options.cap != StrokeCap::Butt;
  for (std::size_t v = 0; v < count; ++v) {
    const bool has_in = closed || v > 0;
    const bool has_out = closed || v + 1 < count;
    const std::size_t in = (v + segments - 1) % segments;
    const std::size_t out = v % segments;
    const Point dir_in = dirs[in];
    const Point dir_out = dirs[out];
    const Point normal_in = normals[in];
    const Point normal_out = normals[out];

    // 开放路径的端点：沿垂线切开；平头端盖的边也是轮廓边，描边内部在路径所在的一侧
    if (!has_in) {
      start_left[v] = p[v] + normal_out * half;
      start_right[v] = p[v] - normal_out * half;
      start_left_rim[v] =
        RimEdge { .incoming = long_edge(out, 1.0f), .outgoing = facing(normal_out, dir_out) };
      start_right_rim[v] =
        RimEdge { .incoming = long_edge(out, -1.0f), .outgoing = facing(normal_out, dir_out) };
    }
    if (!has_out) {
      end_left[v] = p[v] + normal_in * half;
      end_right[v] = p[v] - normal_in * half;
      end_left_rim[v] =
        RimEdge { .incoming = long_edge(in, 1.0f), .outgoing = facing(normal_in, dir_in * -1.0f) };
      end_right_rim[v] =
        RimEdge { .incoming = long_edge(in, -1.0f), .outgoing = facing(normal_in, dir_in * -1.0f) };
    }
    if (!has_in || !has_out) {
      continue;
    }

    const float cross = dir_in.x * dir_out.y - dir_in.y * dir_out.x;
    const float dot = dir_in.x * dir_out.x + dir_in.y * dir_out.y;
    const float length_in = std::sqrt(distance_squared(p[v], p[(v + count - 1) % count]));
    const float length_out = std::sqrt(distance_squared(p[v], p[(v + 1) % count]));

    if (dot > 0.0f && std::abs(cross) < 1.0e-5f) {
      // 共线：两条线段矩形沿同一条垂线首尾相接
      start_left[v] = end_left[v] = p[v] + normal_in * half;
      start_right[v] = end_right[v] = p[v] - normal_in * half;
      start_left_rim[v] = end_left_rim[v] = RimEdge { long_edge(in, 1.0f), long_edge(out, 1.0f) };
      start_right_rim[v] = end_right_rim[v] =
        RimEdge { long_edge(in, -1.0f), long_edge(out, -1.0f) };
      continue;
    }

    // 左转时左侧是弯的内侧：转弯方向为正表示左侧是内侧
    const float turn = cross >= 0.0f ? 1.0f : -1.0f;
    if (dot <= 0.0f && std::abs(cross) < 1.0e-4f * (1.0f - dot)) {
      // 折返：两条线段重合，左、右侧的偏移线互换；线段矩形仍沿垂线切开，前方补一个半圆
      end_left[v] = p[v] + normal_in * half;
      end_right[v] = p[v] - normal_in * half;
      start_right[v] = p[v] - normal_out * half;
      start_left[v] = p[v] + normal_out * half;
      // 两侧重合的长边朝向相同
      end_left_rim[v] = start_right_rim[v] = RimEdge { long_edge(in, 1.0f), long_edge(out, -1.0f) };
      end_right_rim[v] = start_left_rim[v] = RimEdge { long_edge(in, -1.0f), long_edge(out, 1.0f) };
      if (options.join == StrokeJoin::Round) {
        std::vector<Point> chain { end_left[v] };
        append_arc(p[v], normal_in * half, normal_in * -half, -1.0f, half, tolerance, chain);
        Join join { .chain = chain, .apex = p[v], .vertex = v, .on_path = true, .round = true };
        join.rims = chain_rims(chain, p[v], end_left_rim[v], end_right_rim[v]);
        end_left_rim[v] = start_right_rim[v] = join.rims.front();
        end_right_rim[v] = start_left_rim[v] = join.rims.back();
        joins.push_back(std::move(join));
      }
      continue;
    }

    // 外侧在转弯方向的反侧
    const float outer_side = -turn;
    const Point outer_end = p[v] + normal_in * (half * outer_side);    // 进入线段在外侧的垂足
    const Point outer_start = p[v] + normal_out * (half * outer_side); // 离开线段在外侧的垂足
    // 内侧两条偏移线的交点，到拐角点的沿路径距离为 half * tan(转角 / 2)；
    // 交点不能越过相邻线段的另一端，否则切边会穿过相邻的拐角
    const float reach = std::min(
      half * std::sqrt((1.0f - dot) / (1.0f + dot)), 0.95f * std::min(length_in, length_out)
    );
    const Point corner_point = p[v] + normal_in * (half * turn) - dir_in * reach;
    corner[v] = corner_point;
    corner_left[v] = outer_side < 0.0f;

    // 外侧轮廓链：从离开线段的外侧垂足出发，经圆弧、尖角或斜切，到进入线段的外侧垂足
    std::vector<Point> chain { outer_start };
    Join join { .chain = chain, .apex = corner_point, .vertex = v, .turn = turn };
    switch (options.join) {
      case StrokeJoin::Round:
        append_arc(p[v], outer_start - p[v], outer_end - p[v], -turn, half, tolerance, join.chain);
        join.round = true;
        break;
      case StrokeJoin::Miter: {
        const Point bisector = normalized(normal_in + normal_out);
        const float cos_half = bisector.x * normal_in.x + bisector.y * normal_in.y;
        if (cos_half >= 1.0f / std::max(options.miter_limit, 1.0f)) {
          join.chain.push_back(p[v] + bisector * (half * outer_side / cos_half));
        }
        break;
      }
      case StrokeJoin::Bevel: break;
    }
    // 圆弧的采样已含终点，只有在没有生成圆弧时才需要补上
    if (distance_squared(join.chain.back(), outer_end) > kDegenerate) {
      join.chain.push_back(outer_end);
    }
    // 斜接点下方两侧梯形都不负责，由拐角片段承担；它因此要知道相邻的两条内侧长边。
    // 描边内部在内侧长边上位于行进方向的反转弯一侧
    join.extra = {
      ExtraEdge { .origin = corner_point, .direction = dir_in * -turn },
      ExtraEdge { .origin = corner_point, .direction = dir_out * -turn },
    };
    // 链的首尾分别与离开、进入线段的外侧长边相接
    join.rims = chain_rims(
      join.chain,
      p[v],
      RimEdge { .incoming = long_edge(out, outer_side) },
      RimEdge { .outgoing = long_edge(in, outer_side) }
    );
    if (outer_side > 0.0f) {
      end_left[v] = outer_end;
      start_left[v] = outer_start;
      end_left_rim[v] = join.rims.back();
      start_left_rim[v] = join.rims.front();
      end_right[v] = corner_point;
      start_right[v] = corner_point;
    } else {
      end_right[v] = outer_end;
      start_right[v] = outer_start;
      end_right_rim[v] = join.rims.back();
      start_right_rim[v] = join.rims.front();
      end_left[v] = corner_point;
      start_left[v] = corner_point;
    }
    joins.push_back(std::move(join));
  }

  // 内侧偏移线在曲率半径小于半线宽处会翻折：长边不再沿路径前进方向，它不是描边的真实轮廓，不参与抗锯齿
  std::vector<std::uint8_t> left_ok(segments, 1);
  std::vector<std::uint8_t> right_ok(segments, 1);
  for (std::size_t i = 0; i < segments; ++i) {
    const std::size_t j = (i + 1) % count;
    const Point along_left = end_left[j] - start_left[i];
    const Point along_right = end_right[j] - start_right[i];
    left_ok[i] = along_left.x * dirs[i].x + along_left.y * dirs[i].y > 0.0f;
    right_ok[i] = along_right.x * dirs[i].x + along_right.y * dirs[i].y > 0.0f;
  }

  for (const auto &join : joins) {
    if (join.on_path) {
      continue;
    }
    const std::size_t v = join.vertex;
    const std::size_t in = (v + segments - 1) % segments;
    const std::size_t out = v % segments;
    // 斜接点两侧只要有一条长边翻折，斜接点附近就没有可靠的轮廓信息，该顶点不外扩
    const bool ok_in = join.turn > 0.0f ? left_ok[in] != 0 : right_ok[in] != 0;
    const bool ok_out = join.turn > 0.0f ? left_ok[out] != 0 : right_ok[out] != 0;
    if (ok_in && ok_out) {
      // 内侧长边上描边内部在行进方向的另一侧，外法线因此指向空洞
      corner_edge[v] = RimEdge {
        .incoming = facing(dirs[in], normals[in] * -join.turn),
        .outgoing = facing(dirs[out], normals[out] * -join.turn),
      };
    }
    // 内侧是转弯方向的一侧
    RimEdge &end_rim = join.turn > 0.0f ? end_left_rim[v] : end_right_rim[v];
    RimEdge &start_rim = join.turn > 0.0f ? start_left_rim[v] : start_right_rim[v];
    end_rim = corner_edge[v];
    start_rim = corner_edge[v];
  }

  // 开放路径的端盖
  if (!closed) {
    const std::size_t last = count - 1;
    if (options.cap == StrokeCap::Round) {
      // 起点圆头从右侧垂足绕到左侧垂足，终点圆头从左侧垂足绕到右侧垂足
      std::vector<Point> chain { start_right[0] };
      append_arc(p[0], start_right[0] - p[0], start_left[0] - p[0], -1.0f, half, tolerance, chain);
      Join start { .chain = chain, .apex = p[0], .vertex = 0, .on_path = true, .round = true };
      start.rims = chain_rims(
        chain,
        p[0],
        RimEdge { .incoming = long_edge(0, -1.0f) },
        RimEdge { .outgoing = long_edge(0, 1.0f) }
      );
      start_right_rim[0] = start.rims.front();
      start_left_rim[0] = start.rims.back();
      joins.push_back(std::move(start));

      chain = { end_left[last] };
      append_arc(
        p[last], end_left[last] - p[last], end_right[last] - p[last], -1.0f, half, tolerance, chain
      );
      Join finish {
        .chain = chain, .apex = p[last], .vertex = last, .on_path = true, .round = true
      };
      finish.rims = chain_rims(
        chain,
        p[last],
        RimEdge { .incoming = long_edge(segments - 1, 1.0f) },
        RimEdge { .outgoing = long_edge(segments - 1, -1.0f) }
      );
      end_left_rim[last] = finish.rims.front();
      end_right_rim[last] = finish.rims.back();
      joins.push_back(std::move(finish));
    } else if (options.cap == StrokeCap::Square) {
      const Point first_dir = dirs.front();
      const Point first_normal = normals.front();
      const Point last_dir = dirs.back();
      const Point last_normal = normals.back();
      // 接缝上的两个角点与端盖共用同一条长边
      start_left_rim[0] = RimEdge { long_edge(0, 1.0f), long_edge(0, 1.0f) };
      start_right_rim[0] = RimEdge { long_edge(0, -1.0f), long_edge(0, -1.0f) };
      end_left_rim[last] = RimEdge { long_edge(segments - 1, 1.0f), long_edge(segments - 1, 1.0f) };
      end_right_rim[last] =
        RimEdge { long_edge(segments - 1, -1.0f), long_edge(segments - 1, -1.0f) };
      add_own(
        { p[0] - first_normal * half,
          p[0] - first_normal * half - first_dir * half,
          p[0] + first_normal * half - first_dir * half,
          p[0] + first_normal * half },
        { 1, 1, 1, 0 }
      );
      add_own(
        { p[last] + last_normal * half,
          p[last] + last_normal * half + last_dir * half,
          p[last] - last_normal * half + last_dir * half,
          p[last] - last_normal * half },
        { 1, 1, 1, 0 }
      );
    }
  }

  // 每段线段一个梯形：两条长边是描边轮廓，两端是接缝
  for (std::size_t i = 0; i < segments; ++i) {
    const std::size_t j = (i + 1) % count;
    const bool open_start = !closed && i == 0;
    const bool open_end = !closed && j == count - 1;
    add(
      { start_left[i], end_left[j], end_right[j], start_right[i] },
      { left_ok[i],
        static_cast<std::uint8_t>(open_end && !capped),
        right_ok[i],
        static_cast<std::uint8_t>(open_start && !capped) },
      { start_left_rim[i], end_left_rim[j], end_right_rim[j], start_right_rim[i] }
    );
  }

  // 拐角与端盖的连接片段：顶点到链两端的直边是接缝，链是轮廓边
  for (const auto &join : joins) {
    const RimEdge apex_rim = join.on_path ? RimEdge {} : corner_edge[join.vertex];
    if (join.round) {
      std::vector<Point> points { join.apex };
      points.insert(points.end(), join.chain.begin(), join.chain.end());
      std::vector<std::uint8_t> flags(points.size(), 1);
      flags.front() = 0;
      flags.back() = 0;
      std::vector<RimEdge> rims { apex_rim };
      rims.insert(rims.end(), join.rims.begin(), join.rims.end());
      add(points, flags, rims, join.extra);
    } else if (join.chain.size() == 3) {
      // 尖角
      add(
        { join.apex, join.chain[0], join.chain[1], join.chain[2] },
        { 0, 1, 1, 0 },
        { apex_rim, join.rims[0], join.rims[1], join.rims[2] },
        join.extra
      );
    } else {
      // 斜切
      add(
        { join.apex, join.chain[0], join.chain[1] },
        { 0, 1, 0 },
        { apex_rim, join.rims[0], join.rims[1] },
        join.extra
      );
    }
  }
  return pieces;
}

namespace {

/**
 * 把轮廓边的方向换算成指向描边外部的单位法线，零向量原样返回。
 * @param direction 轮廓边方向，描边内部在其左侧
 * @param mirror 变换为镜像时取 -1，镜像会交换左右
 */
Point outward_normal(const Point direction, const float mirror) noexcept {
  const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
  if (length < 1.0e-6f) {
    return Point {};
  }
  return Point { .x = mirror * direction.y / length, .y = -mirror * direction.x / length };
}

/**
 * 相邻两条轮廓边法线的斜接位移，使过渡带以真实轮廓为中心。
 * 只有一条边时沿该边的法线外扩半像素；两条边都没有或方向相反（轮廓在此折返）时不外扩。
 * @param incoming 进入顶点的轮廓边外法线
 * @param outgoing 离开顶点的轮廓边外法线
 */
Point rim_offset(const Point incoming, const Point outgoing) noexcept {
  const bool has_incoming = incoming.x != 0.0f || incoming.y != 0.0f;
  const bool has_outgoing = outgoing.x != 0.0f || outgoing.y != 0.0f;
  if (!has_incoming || !has_outgoing) {
    return has_incoming ? incoming * 0.5f : has_outgoing ? outgoing * 0.5f : Point {};
  }
  const float denominator = 1.0f + incoming.x * outgoing.x + incoming.y * outgoing.y;
  if (denominator <= 1.0e-3f) {
    return Point {};
  }
  Point miter {
    .x = (incoming.x + outgoing.x) / denominator,
    .y = (incoming.y + outgoing.y) / denominator,
  };
  constexpr float kMaxMiter = 4.0f; // 斜接长度上限（像素），限制尖角处过渡带的范围
  const float length = std::sqrt(miter.x * miter.x + miter.y * miter.y);
  if (length > kMaxMiter) {
    miter = miter * (kMaxMiter / length);
  }
  return miter * 0.5f;
}

/**
 * 三角化单个简单多边形。
 * 只有标记为轮廓边的边参与抗锯齿；顶点沿轮廓法线外扩半像素，使过渡带完整覆盖轮廓两侧。
 * 每个三角形最多携带 kEdgeSlots 条轮廓边：除了三角形自身的轮廓边，还包括顶点处与之相邻的轮廓边，
 * 否则过渡带内的片元会按全覆盖处理（例如被切成两个三角形的描边梯形，靠内侧的三角形不含外侧长边）。
 * @param points 多边形顶点（目标坐标）
 * @param flags 与顶点等长的逐边标记，为空表示全部是轮廓边
 * @param rim 与顶点等长的外扩依据，为空表示按本多边形自身的轮廓边外扩
 * @param extra 相邻片段的轮廓边，与外扩区域相邻但不属于本多边形
 * @param mirror 变换行列式为负（镜像）时取 -1
 * @param color 填充颜色
 * @param out 输出的三角形顶点
 */
void triangulate_polygon(
  const std::vector<Point> &points,
  const std::span<const std::uint8_t> flags,
  const std::span<const RimEdge> rim,
  const std::span<const ExtraEdge> extra,
  const float mirror,
  const Color color,
  std::vector<FillVertex> &out
) {
  const bool flagged = flags.size() == points.size();
  const bool rimmed = rim.size() == points.size();
  std::vector<Point> pts;
  std::vector<std::uint8_t> is_edge;
  std::vector<Point> rim_in;
  std::vector<Point> rim_out;
  pts.reserve(points.size());
  for (std::size_t i = 0; i < points.size(); ++i) {
    const bool boundary = !flagged || flags[i] != 0;
    if (!pts.empty() && distance_squared(points[i], pts.back()) <= kDegenerate) {
      // 重合点并入前一个顶点，对应的边只要有一条是轮廓边就保留
      is_edge.back() = is_edge.back() || boundary;
      continue;
    }
    pts.push_back(points[i]);
    is_edge.push_back(boundary);
    if (rimmed) {
      rim_in.push_back(outward_normal(rim[i].incoming, mirror));
      rim_out.push_back(outward_normal(rim[i].outgoing, mirror));
    }
  }
  if (pts.size() > 1 && distance_squared(pts.front(), pts.back()) <= kDegenerate) {
    is_edge.front() = is_edge.front() || is_edge.back();
    pts.pop_back();
    is_edge.pop_back();
    if (rimmed) {
      rim_in.pop_back();
      rim_out.pop_back();
    }
  }
  const std::size_t count = pts.size();
  if (count < 3) {
    return;
  }

  float area = 0.0f;
  for (std::size_t i = 0; i < count; ++i) {
    const auto &p0 = pts[i];
    const auto &p1 = pts[(i + 1) % count];
    area += p0.x * p1.y - p1.x * p0.y;
  }
  const float winding = area >= 0.0f ? 1.0f : -1.0f;

  // 统一为与多边形相同的绕向后，每条边前进方向的右侧是外侧
  std::vector<Point> normal(count);
  for (std::size_t i = 0; i < count; ++i) {
    const Point d = pts[(i + 1) % count] - pts[i];
    const float len = std::sqrt(d.x * d.x + d.y * d.y);
    normal[i] = Point { .x = winding * d.y / len, .y = -winding * d.x / len };
  }
  // 各三角形共用的顶点取同一个外扩位移，外扩后的三角形才能无缝拼合
  std::vector<Point> offset(count);
  for (std::size_t i = 0; i < count; ++i) {
    if (rimmed) {
      offset[i] = rim_offset(rim_in[i], rim_out[i]);
    } else {
      const std::size_t incoming = (i + count - 1) % count;
      offset[i] = rim_offset(
        is_edge[incoming] ? normal[incoming] : Point {}, is_edge[i] ? normal[i] : Point {}
      );
    }
  }

  // 顶点是否为凸角
  const auto is_convex = [&](const std::size_t v) {
    const Point &prev = pts[(v + count - 1) % count];
    const Point &curr = pts[v];
    const Point &next = pts[(v + 1) % count];
    const float turn =
      (curr.x - prev.x) * (next.y - curr.y) - (curr.y - prev.y) * (next.x - curr.x);
    return turn * winding > 0.0f;
  };

  // 输出一个三角形；边 (a,b)、(b,c)、(c,a) 只有在两端点相邻时才是多边形的边
  const auto emit = [&](const std::size_t a, const std::size_t b, const std::size_t c) {
    const Point pa = pts[a];
    const Point pb = pts[b];
    const Point pc = pts[c];
    const float cross = (pb.x - pa.x) * (pc.y - pa.y) - (pb.y - pa.y) * (pc.x - pa.x);
    if (std::abs(cross) <= 1.0e-9f) {
      return;
    }
    std::size_t tri[3] = { a, b, c };
    if (cross * winding < 0.0f) {
      // 交换 b、c 恢复绕向
      std::swap(tri[1], tri[2]);
    }
    // 三角形的第 k 条边由 tri[k] 指向 tri[(k+1)%3]，两端点相邻且标记为轮廓边时才是多边形的轮廓边
    const auto is_own = [&](const int k) {
      const std::size_t from = tri[k];
      return (from + 1) % count == tri[(k + 1) % 3] && is_edge[from] != 0;
    };
    // 顶点 tri[j] 的进入边、离开边是否属于本三角形
    const auto has_incoming = [&](const int j) {
      return tri[(j + 2) % 3] == (tri[j] + count - 1) % count;
    };
    const auto has_outgoing = [&](const int j) {
      return tri[(j + 1) % 3] == (tri[j] + 1) % count;
    };

    // 收集轮廓边：自身的轮廓边优先；顶点处另一条邻边是接缝时必须补上（薄片片段的另一侧）；
    // 凸角处的延长邻边用于裁掉拐角外侧过渡带；凹角处的延长边会切进多边形内部，不能补
    constexpr std::size_t kEdgeSlots = 5; // 与 FillVertex::edge 等长
    // 轮廓边的编号：不小于零是多边形的边下标，负数 -1 - k 是第 k 条相邻片段的轮廓边
    struct Candidate {
      std::size_t priority = 0; // 越小越重要
      std::ptrdiff_t edge = 0;  // 轮廓边编号
      auto operator<=>(const Candidate &) const = default;
    };
    // 三角形三个顶点各带两条邻边，再加相邻片段的轮廓边
    std::array<Candidate, 6 + 8> candidates {};
    std::size_t candidate_count = 0;
    const auto add_candidate = [&](const std::size_t priority, const std::ptrdiff_t edge) {
      if (candidate_count == candidates.size()) {
        return;
      }
      for (std::size_t k = 0; k < candidate_count; ++k) {
        if (candidates[k].edge == edge) {
          return;
        }
      }
      candidates[candidate_count++] = Candidate { .priority = priority, .edge = edge };
    };
    for (std::size_t k = extra.size(); k-- > 0;) {
      add_candidate(1, -1 - static_cast<std::ptrdiff_t>(k));
    }
    for (int k = 0; k < 3; ++k) {
      if (is_own(k)) {
        add_candidate(0, tri[k]);
      }
    }
    for (int j = 0; j < 3; ++j) {
      const std::size_t in_edge = (tri[j] + count - 1) % count;
      const std::size_t out_edge = tri[j];
      const bool in_boundary = is_edge[in_edge] != 0;
      const bool out_boundary = is_edge[out_edge] != 0;
      if (in_boundary && !has_incoming(j)) {
        if (!out_boundary) {
          add_candidate(1, in_edge);
        } else if (is_convex(tri[j])) {
          add_candidate(2, in_edge);
        }
      }
      if (out_boundary && !has_outgoing(j)) {
        if (!in_boundary) {
          add_candidate(1, out_edge);
        } else if (is_convex(tri[j])) {
          add_candidate(2, out_edge);
        }
      }
    }
    // 按优先级取前 kEdgeSlots 条，再按路径顺序排列，相邻槽位因此对应路径上首尾相接的边
    const auto first = candidates.begin();
    const auto last = first + static_cast<std::ptrdiff_t>(candidate_count);
    std::sort(first, last);
    const std::size_t edge_count = std::min(candidate_count, kEdgeSlots);
    std::sort(
      first,
      first + static_cast<std::ptrdiff_t>(edge_count),
      [](const Candidate &lhs, const Candidate &rhs) {
        return lhs.edge < rhs.edge;
      }
    );

    for (int j = 0; j < 3; ++j) {
      const Point origin = pts[tri[j]];
      const Point shift = offset[tri[j]];
      FillVertex vertex;
      vertex.x = origin.x + shift.x;
      vertex.y = origin.y + shift.y;
      vertex.color = color;
      for (std::size_t k = 0; k < edge_count; ++k) {
        // 边距函数在外扩后的顶点位置取值：外扩边界处为 +0.5，沿法线到真实轮廓处为 0，
        // 过渡带因此以真实轮廓为中心，梯度恒为 1；若按原始顶点取值，整个形状会向外撑粗半像素
        const std::ptrdiff_t edge = candidates[k].edge;
        if (edge >= 0) {
          const auto index = static_cast<std::size_t>(edge);
          vertex.edge[k] = normal[index].x * (vertex.x - pts[index].x)
                           + normal[index].y * (vertex.y - pts[index].y);
        } else {
          const auto index = static_cast<std::size_t>(-1 - edge);
          const Point n = outward_normal(extra[index].direction, mirror);
          vertex.edge[k] =
            n.x * (vertex.x - extra[index].origin.x) + n.y * (vertex.y - extra[index].origin.y);
        }
      }
      for (std::size_t k = edge_count; k < kEdgeSlots; ++k) {
        vertex.edge[k] = kInsideEdge;
      }
      out.push_back(vertex);
    }
  };

  // 耳切：反复剪掉不包含其他顶点的凸耳
  std::vector<std::size_t> indices(count);
  std::iota(indices.begin(), indices.end(), std::size_t { 0 });
  std::size_t guard = count * count;
  while (indices.size() > 3 && guard-- > 0) {
    bool clipped = false;
    const std::size_t size = indices.size();
    for (std::size_t i = 0; i < size; ++i) {
      const auto prev = indices[(i + size - 1) % size];
      const auto curr = indices[i];
      const auto next = indices[(i + 1) % size];
      const Point a = pts[prev];
      const Point b = pts[curr];
      const Point c = pts[next];
      const float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
      if (cross * winding <= 1.0e-7f) {
        continue;
      }
      bool contains_other = false;
      for (const auto other : indices) {
        if (other == prev || other == curr || other == next) {
          continue;
        }
        const Point p = pts[other];
        const float d1 = ((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x)) * winding;
        const float d2 = ((c.x - b.x) * (p.y - b.y) - (c.y - b.y) * (p.x - b.x)) * winding;
        const float d3 = ((a.x - c.x) * (p.y - c.y) - (a.y - c.y) * (p.x - c.x)) * winding;
        if (d1 >= 0.0f && d2 >= 0.0f && d3 >= 0.0f) {
          contains_other = true;
          break;
        }
      }
      if (contains_other) {
        continue;
      }
      emit(prev, curr, next);
      indices.erase(indices.begin() + static_cast<std::ptrdiff_t>(i));
      clipped = true;
      break;
    }
    if (!clipped) {
      break;
    }
  }
  // 自相交等退化情况回退为扇形
  for (std::size_t i = 1; i + 1 < indices.size(); ++i) {
    emit(indices[0], indices[i], indices[i + 1]);
  }
}

} // namespace

void tessellate_fill(
  const std::span<const Contour> contours,
  const Color color,
  const Matrix &matrix,
  std::vector<FillVertex> &out
) {
  std::vector<Point> mapped;
  std::vector<RimEdge> mapped_rim;
  std::vector<ExtraEdge> mapped_extra;
  const float determinant = matrix.scale_x * matrix.scale_y - matrix.skew_x * matrix.skew_y;
  const float mirror = determinant < 0.0f ? -1.0f : 1.0f;
  for (const auto &contour : contours) {
    if (contour.points.size() < 3) {
      continue;
    }
    mapped.clear();
    mapped_rim.clear();
    mapped_extra.clear();
    mapped.reserve(contour.points.size());
    for (std::size_t i = 0; i < contour.points.size(); ++i) {
      mapped.push_back(matrix.map_point(contour.points[i].x, contour.points[i].y));
      if (i < contour.rim.size()) {
        mapped_rim.push_back(
          RimEdge {
            .incoming = matrix.map_vector(contour.rim[i].incoming.x, contour.rim[i].incoming.y),
            .outgoing = matrix.map_vector(contour.rim[i].outgoing.x, contour.rim[i].outgoing.y),
          }
        );
      }
    }
    for (const auto &edge : contour.extra) {
      mapped_extra.push_back(
        ExtraEdge {
          .origin = matrix.map_point(edge.origin.x, edge.origin.y),
          .direction = matrix.map_vector(edge.direction.x, edge.direction.y),
        }
      );
    }
    triangulate_polygon(mapped, contour.boundary, mapped_rim, mapped_extra, mirror, color, out);
  }
}

} // namespace yuri::graphics::geometry
