// 可复用的三维场景快照。世界右手系，+Y 向上，单位和光照由调用方指定。
export module yuri.graphics.scene;

import std;
import yuri.graphics.types;

export namespace yuri::graphics::scene {

struct Vec2 {
  float x = 0, y = 0;

  /** 按分量精确比较投影中心。 */
  constexpr bool operator==(const Vec2 &) const = default;
};

struct Vec3 {
  float x = 0, y = 0, z = 0;

  /** 按分量精确比较位置和方向。 */
  constexpr bool operator==(const Vec3 &) const = default;

  constexpr Vec3 operator+(Vec3 b) const {
    return { x + b.x, y + b.y, z + b.z };
  }

  constexpr Vec3 operator-(Vec3 b) const {
    return { x - b.x, y - b.y, z - b.z };
  }

  constexpr Vec3 operator*(float s) const {
    return { x * s, y * s, z * s };
  }
};

struct Vec4 {
  float x = 0, y = 0, z = 0, w = 0;
};

constexpr float dot(Vec3 a, Vec3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

constexpr Vec3 cross(Vec3 a, Vec3 b) {
  return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

inline float length(Vec3 v) {
  return std::sqrt(dot(v, v));
}

inline Vec3 unit(Vec3 v, Vec3 fallback = { 0, 1, 0 }) {
  const float n = length(v);
  return n > 1e-7f && std::isfinite(n) ? v * (1.f / n) : fallback;
}

constexpr Vec4 rgba(std::uint32_t rgb, float alpha = 1.f) {
  return { ((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, alpha };
}

// surface.w 指定着色模型，4..6 取实例上的三个可调自发光通道。
namespace shading {

constexpr float lit = 0, unlit = 1, soft_decal = 2, ground = 3;
constexpr float channel_r = 4, channel_g = 5, channel_b = 6, glass = 7;

} // namespace shading

struct Vertex {
  Vec3 position;
  Vec3 normal { 0, 1, 0 };
  Vec4 color { 1, 1, 1, 1 };                 // sRGB，非预乘
  Vec4 surface { .82f, 0, 0, shading::lit }; // 粗糙度、金属度、自发光、着色模型
  Vec2 uv;
};

// 三个列向量为正交基乘各轴缩放，w 分量保存平移。通用节点矩阵在导入时烘焙。
struct Instance {
  Vec4 axis_x { 1, 0, 0, 0 };
  Vec4 axis_y { 0, 1, 0, 0 };
  Vec4 axis_z { 0, 0, 1, 0 };
  Vec4 tint { 1, 1, 1, 1 };
  Vec4 channels {};

  static Instance basis(Vec3 origin, Vec3 x, Vec3 y, Vec3 z) {
    return { { x.x, x.y, x.z, origin.x },
             { y.x, y.y, y.z, origin.y },
             { z.x, z.y, z.z, origin.z } };
  }

  static Instance at(Vec3 p, float yaw = 0, Vec3 scale = { 1, 1, 1 }) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return basis(
      p, { c * scale.x, 0, -s * scale.x }, { 0, scale.y, 0 }, { s * scale.z, 0, c * scale.z }
    );
  }
};

static_assert(sizeof(Vertex) == 64 && sizeof(Instance) == 80);

struct Mesh {
  std::vector<Vertex> vertices;
  std::vector<std::uint32_t> indices;
  ImagePtr base_color;
  bool transparent = false;
  float alpha_cutoff = 0;
  bool single_layer = false; // 整体淡出的实心网格仅混合最近一层
  // 动态无贴图四边形，每组四点按 012、023 索引，整组只用 unlit 或 ground。
  bool flat_quads = false;
};

using MeshPtr = std::shared_ptr<const Mesh>;

struct Camera {
  Vec3 eye { 0, 5, 10 };
  Vec3 target { 0, 0, 0 };
  Vec3 up { 0, 1, 0 };
  float fov_y = .72f; // 垂直弧度
  float near_z = .12f;
  float far_z = 450.f;
  Vec2 center { .5f, .5f }; // 归一化投影中心，左上角为原点

  /** 所有视图和投影参数都相同才允许复用画面。 */
  constexpr bool operator==(const Camera &) const = default;
};

struct Light {
  Vec3 direction { -.45f, .85f, .28f };
  float ambient = .56f;
  Vec4 horizon = rgba(0x3b425a);
  float fog_start = 14;
  float fog_end = 90;
};

// HLSL 常量缓冲与 GLES uniform 数组共用布局。
struct alignas(16) Uniforms {
  Vec4 eye, right, up, forward, lens, sun, sky, haze;
};

static_assert(sizeof(Uniforms) == 128);

inline Uniforms uniforms(const Camera &c, const Light &l, float aspect) {
  const Vec3 f = unit(c.target - c.eye, { 0, 0, -1 });
  const Vec3 r = unit(cross(f, c.up), { 1, 0, 0 });
  const Vec3 u = unit(cross(r, f));
  const Vec3 d = unit(l.direction);
  const float sy = 1.f / std::tan(std::clamp(c.fov_y, .04f, 3.f) * .5f);
  const float n = std::max(.001f, c.near_z), z = std::max(n + .01f, c.far_z);
  return { { c.eye.x, c.eye.y, c.eye.z, 0 },
           { r.x, r.y, r.z, sy / std::max(.01f, aspect) },
           { u.x, u.y, u.z, sy },
           { f.x, f.y, f.z, n },
           { 2 * c.center.x - 1, 1 - 2 * c.center.y, z / (z - n), -n * z / (z - n) },
           { d.x, d.y, d.z, l.ambient },
           l.horizon,
           { l.fog_start, std::max(l.fog_end, l.fog_start + .01f), 0, 0 } };
}

// CPU 剔除与验证使用和着色器相同的离轴透视。返回归一化位置和沿视线的深度。
inline Vec3 project(const Uniforms &u, Vec3 p) {
  const auto dp = [&](Vec4 a) {
    return dot(p - Vec3 { u.eye.x, u.eye.y, u.eye.z }, { a.x, a.y, a.z });
  };
  const float z = dp(u.forward), w = std::max(z, .0001f);
  return { .5f * (1 + u.lens.x + dp(u.right) * u.right.w / w),
           .5f * (1 - u.lens.y - dp(u.up) * u.up.w / w),
           z };
}

struct Group {
  MeshPtr mesh;
  std::vector<Instance> instances;
  bool blend = false;
  float sort_depth = 0;
};

struct RenderStats {
  std::uint32_t width = 0, height = 0, samples = 0, draws = 0, instances = 0;
  std::uint64_t triangles = 0, upload_bytes = 0;
};

struct Frame {
  Camera camera;
  Light light;
  unsigned samples = 4;
  std::vector<Group> groups;
  // 仅在拥有图形设备的线程、提交后读取。CPU 准备阶段不共享可变队列。
  mutable RenderStats stats;

  void add(const MeshPtr &mesh, const Instance &value = {}, float depth = 0) {
    if (!mesh || mesh->indices.empty() || mesh->vertices.empty() || value.tint.w <= 0) {
      return;
    }
    const bool blend = mesh->transparent || value.tint.w < .9999f;
    // 不透明实例按网格合并，透明实例仅在同一深度合并。
    for (auto &g : groups) {
      if (g.mesh == mesh && g.blend == blend && (!blend || g.sort_depth == depth)) {
        g.instances.push_back(value);
        return;
      }
    }
    groups.push_back({ mesh, { value }, blend, depth });
  }
};

using FramePtr = std::shared_ptr<const Frame>;

// 每个设备复用排序和上传暂存，避免跨帧持有业务快照。
struct Prepared {
  std::vector<const Group *> order;
  std::vector<Instance> instances;
  Uniforms params {};
  RenderStats stats {};

  void prepare(const Frame &frame, unsigned w, unsigned h, unsigned samples) {
    stats = { w, h, samples };
    params = uniforms(frame.camera, frame.light, float(w) / float(h));
    order.clear();
    instances.clear();
    for (const auto &g : frame.groups) {
      if (g.mesh && !g.instances.empty() && !g.mesh->indices.empty()) {
        order.push_back(&g);
      }
    }
    std::stable_sort(order.begin(), order.end(), [](const Group *a, const Group *b) {
      if (a->blend != b->blend) {
        return !a->blend;
      }
      return a->blend && a->sort_depth > b->sort_depth;
    });
    for (const auto *g : order) {
      instances.insert(instances.end(), g->instances.begin(), g->instances.end());
      // 最后一个分量由后端保留，避免为每个材质再次更新常量缓冲。
      for (auto it = instances.end() - g->instances.size(); it != instances.end(); ++it) {
        it->channels.w = (g->mesh->base_color ? 2.f : 0.f) + g->mesh->alpha_cutoff;
      }
      stats.triangles += (g->mesh->indices.size() / 3) * g->instances.size();
    }
    stats.draws = static_cast<unsigned>(order.size());
    stats.instances = static_cast<unsigned>(instances.size());
    stats.upload_bytes = instances.size() * sizeof(Instance) + sizeof(Uniforms);
  }
};

// 按包围盒的屏幕尺寸分级，临界区沿用上一档。
inline unsigned choose_lod(float pixels, unsigned previous, float near_px, float far_px) {
  if (pixels >= near_px * (previous == 0 ? .90f : 1.10f)) {
    return 0;
  }
  if (pixels >= far_px * (previous <= 1 ? .90f : 1.10f)) {
    return 1;
  }
  return 2;
}

} // namespace yuri::graphics::scene
