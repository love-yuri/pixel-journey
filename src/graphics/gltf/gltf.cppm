// glTF 2.0 静态网格。cgltf 的声明与实现只在这个模块屏障内可见。
module;
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

export module yuri.graphics.gltf;

import std;
import yuri.graphics.types;
import yuri.graphics.scene;

export namespace yuri::graphics::gltf {

struct Part {
  std::string material;
  scene::MeshPtr mesh;
};

struct Model {
  std::vector<Part> parts;
  scene::Vec3 minimum { 1e20f, 1e20f, 1e20f };
  scene::Vec3 maximum { -1e20f, -1e20f, -1e20f };
};

// 仅从本地加载 .glb / .gltf，异常包含文件名及具体失败原因。
Model load(const std::filesystem::path &file);

} // namespace yuri::graphics::gltf

namespace yuri::graphics::gltf {
namespace {

using namespace scene;
namespace fs = std::filesystem;
constexpr std::size_t kSizeLimit = 64u << 20;

void require(bool condition, std::string_view reason) {
  if (!condition) {
    throw std::runtime_error(std::string(reason));
  }
}

std::string read(const fs::path &file) {
  std::ifstream input(file, std::ios::binary | std::ios::ate);
  const auto size = input.tellg();
  require(input && size > 0 && std::uint64_t(size) <= kSizeLimit, "文件缺失或长度非法");
  std::string bytes(static_cast<std::size_t>(size), '\0');
  input.seekg(0);
  require(bool(input.read(bytes.data(), size)), "文件读取失败");
  return bytes;
}

std::string resource(const fs::path &root, std::string_view uri) {
  if (uri.starts_with("data:")) {
    const auto sep = uri.find(";base64,");
    require(sep != std::string_view::npos, "不支持该 data URI");
    std::string out;
    std::uint32_t bits = 0;
    unsigned count = 0;
    constexpr std::string_view chars =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (const char ch : uri.substr(sep + 8)) {
      if (ch == '=') {
        break;
      }
      const auto n = chars.find(ch);
      require(n != std::string_view::npos, "非法 base64");
      bits = (bits << 6) | std::uint32_t(n);
      count += 6;
      if (count >= 8) {
        count -= 8;
        out.push_back(char((bits >> count) & 255));
      }
    }
    return out;
  }
  require(
    !uri.empty() && uri.find_first_of(":\\%?#") == std::string_view::npos, "只允许本地相对 URI"
  );
  const fs::path relative(uri);
  require(!relative.is_absolute() && !relative.has_root_path(), "拒绝绝对路径");
  const auto path = fs::canonical(root / relative);
  const auto rel = path.lexically_relative(root);
  require(!rel.empty() && *rel.begin() != "..", "资源超出模型目录");
  return read(path);
}

class Importer {
  std::string bytes_;
  fs::path root_;
  std::vector<std::string> buffers_;
  std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data_ { nullptr, cgltf_free };
  std::unordered_map<const cgltf_image *, ImagePtr> images_;
  std::unordered_set<const cgltf_node *> visited_;
  Model model_;
  std::size_t total_vertices_ = 0, total_indices_ = 0;

  ImagePtr texture(const cgltf_texture_view &view) {
    if (!view.texture) {
      return {};
    }
    require(!view.has_transform && view.texcoord == 0, "目前只支持 TEXCOORD_0");
    const auto *image = view.texture->image;
    require(image != nullptr, "缺少基础色贴图");
    auto &out = images_[image];
    if (out) {
      return out;
    }
    if (image->buffer_view) {
      auto *v = image->buffer_view;
      out =
        Image::from_encoded({ reinterpret_cast<const char *>(cgltf_buffer_view_data(v)), v->size });
    } else if (image->uri) {
      out = Image::from_encoded(resource(root_, image->uri));
    }
    require(out && out->width() <= 8192 && out->height() <= 8192, "贴图解码或尺寸异常");
    return out;
  }

  static std::vector<float> values(const cgltf_accessor *a, unsigned n, std::size_t count) {
    if (!a) {
      return {};
    }
    require(a->count == count && cgltf_num_components(a->type) == n, "属性布局不匹配");
    std::vector<float> result(n * count);
    require(
      cgltf_accessor_unpack_floats(a, result.data(), result.size()) == result.size(), "属性解包失败"
    );
    for (float v : result) {
      require(std::isfinite(v), "属性包含非法数值");
    }
    return result;
  }

  void primitive(const cgltf_primitive &p, const float *m) {
    require(
      p.type == cgltf_primitive_type_triangles && !p.has_draco_mesh_compression,
      "仅支持未压缩三角网格"
    );
    const auto *positions = cgltf_find_accessor(&p, cgltf_attribute_type_position, 0);
    require(positions && positions->count > 0, "网格没有顶点");
    const auto count = positions->count;
    const auto num_indices = p.indices ? p.indices->count : count;
    require(
      count <= 2000000 && num_indices <= 6000000 && num_indices % 3 == 0
        && (total_vertices_ += count) <= 2000000 && (total_indices_ += num_indices) <= 6000000,
      "顶点或索引数量非法"
    );
    const auto pos = values(positions, 3, count);
    const auto normal = values(cgltf_find_accessor(&p, cgltf_attribute_type_normal, 0), 3, count);
    const auto uv = values(cgltf_find_accessor(&p, cgltf_attribute_type_texcoord, 0), 2, count);
    const auto *colors = cgltf_find_accessor(&p, cgltf_attribute_type_color, 0);
    const unsigned nc = colors && colors->type == cgltf_type_vec4 ? 4 : 3;
    const auto color = values(colors, nc, count);
    const Vec3 x { m[0], m[1], m[2] }, y { m[4], m[5], m[6] }, z { m[8], m[9], m[10] };
    const Vec3 nx = cross(y, z), ny = cross(z, x), nz = cross(x, y);
    const float det = dot(x, nx);
    require(std::isfinite(det) && std::abs(det) > 1e-12f, "退化节点变换");
    auto mesh = std::make_shared<Mesh>();
    Vec4 factor { 1, 1, 1, 1 }, surface { 1, 1, 0, shading::lit };
    std::string name;
    if (const auto *mat = p.material) {
      if (mat->name) {
        name = mat->name;
      }
      const auto &pbr = mat->pbr_metallic_roughness;
      const auto &c = pbr.base_color_factor;
      factor = { c[0], c[1], c[2], mat->alpha_mode == cgltf_alpha_mode_opaque ? 1.f : c[3] };
      mesh->base_color = texture(pbr.base_color_texture);
      mesh->transparent = mat->alpha_mode == cgltf_alpha_mode_blend;
      if (mat->alpha_mode == cgltf_alpha_mode_mask) {
        mesh->alpha_cutoff = mat->alpha_cutoff;
      }
      const auto &e = mat->emissive_factor;
      surface = { pbr.roughness_factor,
                  pbr.metallic_factor,
                  std::max({ e[0], e[1], e[2] }),
                  mat->unlit ? shading::unlit : shading::lit };
    }
    mesh->vertices.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
      auto &v = mesh->vertices[i];
      v.position =
        Vec3 { m[12], m[13], m[14] } + x * pos[3 * i] + y * pos[3 * i + 1] + z * pos[3 * i + 2];
      require(std::isfinite(dot(v.position, v.position)), "位置溢出");
      if (!normal.empty()) {
        v.normal = unit(
          (nx * normal[i * 3] + ny * normal[i * 3 + 1] + nz * normal[i * 3 + 2]) * (1.f / det)
        );
      } else {
        v.normal = {};
      }
      auto &a = model_.minimum;
      auto &b = model_.maximum;
      a = { std::min(a.x, v.position.x), std::min(a.y, v.position.y), std::min(a.z, v.position.z) };
      b = { std::max(b.x, v.position.x), std::max(b.y, v.position.y), std::max(b.z, v.position.z) };
      const auto channel = [&](float f, unsigned j) {
        const float s = f * (color.empty() || j >= nc ? 1.f : color[nc * i + j]);
        require(std::isfinite(s), "材质数值非法");
        return std::clamp(s, 0.f, 1.f);
      };
      v.color = { std::sqrt(channel(factor.x, 0)),
                  std::sqrt(channel(factor.y, 1)),
                  std::sqrt(channel(factor.z, 2)),
                  channel(factor.w, 3) };
      v.surface = surface;
      if (!uv.empty()) {
        v.uv = { uv[i * 2], uv[i * 2 + 1] };
      }
    }
    mesh->indices.resize(num_indices);
    require(!p.indices || !p.indices->is_sparse, "暂不支持稀疏索引");
    for (std::size_t i = 0; i < num_indices; ++i) {
      const auto index = p.indices ? cgltf_accessor_read_index(p.indices, i) : i;
      require(index < count, "三角形索引越界");
      mesh->indices[i] = std::uint32_t(index);
    }
    for (std::size_t i = 0; i < num_indices; i += 3) {
      if (det < 0) {
        std::swap(mesh->indices[i + 1], mesh->indices[i + 2]);
      }
      if (normal.empty()) {
        auto &a = mesh->vertices[mesh->indices[i]];
        auto &b = mesh->vertices[mesh->indices[i + 1]];
        auto &c = mesh->vertices[mesh->indices[i + 2]];
        const Vec3 n = cross(b.position - a.position, c.position - a.position);
        for (auto *v : { &a, &b, &c }) {
          v->normal = v->normal + n;
        }
      }
    }
    if (normal.empty()) {
      for (auto &v : mesh->vertices) {
        v.normal = unit(v.normal);
      }
    }
    model_.parts.push_back({ std::move(name), std::move(mesh) });
  }

  void node(const cgltf_node &n, unsigned depth = 0) {
    require(depth < 128 && visited_.insert(&n).second, "非法节点层级");
    require(!n.skin, "不支持骨骼网格");
    if (n.mesh) {
      float m[16];
      cgltf_node_transform_world(&n, m);
      for (std::size_t i = 0; i < n.mesh->primitives_count; ++i) {
        primitive(n.mesh->primitives[i], m);
      }
    }
    for (std::size_t i = 0; i < n.children_count; ++i) {
      node(*n.children[i], depth + 1);
    }
  }

public:
  Model run(const fs::path &path) {
    root_ = fs::canonical(path).parent_path();
    bytes_ = read(path);
    cgltf_options options {};
    cgltf_data *raw = nullptr;
    require(
      cgltf_parse(&options, bytes_.data(), bytes_.size(), &raw) == cgltf_result_success,
      "glTF 文件解析失败"
    );
    data_.reset(raw);
    auto &d = *raw;
    for (std::size_t i = 0; i < d.extensions_required_count; ++i) {
      require(
        std::string_view(d.extensions_required[i]) == "KHR_materials_unlit",
        "缺少必需的 glTF 扩展支持"
      );
    }
    buffers_.resize(d.buffers_count);
    std::size_t loaded = 0;
    for (std::size_t i = 0; i < d.buffers_count; ++i) {
      auto &b = d.buffers[i];
      require(b.size <= kSizeLimit - loaded, "缓冲超出预算");
      loaded += b.size;
      if (b.uri) {
        buffers_[i] = resource(root_, b.uri);
        require(buffers_[i].size() >= b.size, "缓冲截断");
        b.data = buffers_[i].data();
      } else {
        require(!i && d.bin && d.bin_size >= b.size, "GLB 缺少二进制块");
        b.data = const_cast<void *>(d.bin);
      }
      b.data_free_method = cgltf_data_free_method_none;
    }
    for (std::size_t i = 0; i < d.buffer_views_count; ++i) {
      const auto &v = d.buffer_views[i];
      require(
        v.buffer && v.offset <= v.buffer->size && v.size <= v.buffer->size - v.offset, "视图越界"
      );
    }
    for (std::size_t i = 0; i < d.accessors_count; ++i) {
      const auto &a = d.accessors[i];
      require(
        a.count && a.count <= 6000000 && a.offset <= kSizeLimit && a.stride <= kSizeLimit,
        "访问器越界"
      );
    }
    require(cgltf_validate(raw) == cgltf_result_success, "glTF 数据结构不合法");
    auto *active = d.scene ? d.scene : d.scenes;
    if (active && d.scenes_count) {
      for (std::size_t i = 0; i < active->nodes_count; ++i) {
        node(*active->nodes[i]);
      }
    } else {
      for (std::size_t i = 0; i < d.nodes_count; ++i) {
        if (!d.nodes[i].parent) {
          node(d.nodes[i]);
        }
      }
    }
    require(!model_.parts.empty(), "没有可绘制的网格");
    return std::move(model_);
  }
};

} // namespace

Model load(const std::filesystem::path &file) {
  try {
    return Importer {}.run(file);
  } catch (const std::exception &e) {
    throw std::runtime_error(file.filename().string() + ": " + e.what());
  }
}

} // namespace yuri::graphics::gltf
