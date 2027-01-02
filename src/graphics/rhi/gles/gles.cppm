module;

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>
#include <android/native_window.h>

export module yuri.graphics.rhi.gles;

import std;
export import :shaders;
export import :scene_pass;
import yuri.graphics.rhi.core;
import yuri.graphics.types;
import yuri.graphics.text;
import yuri.graphics.canvas;
import yuri.profiling;

namespace yuri::graphics::rhi::gles {

/**
 * 编译并链接着色器，失败时把驱动诊断写入 Android 日志。
 * @param vertex 顶点源代码
 * @param fragment 片元源代码
 */
GLuint link_program(const char *vertex, const char *fragment) {
  const auto program = glCreateProgram();
  char log[2048] {};
  GLint ok = 0;
  for (const GLenum stage : { GL_VERTEX_SHADER, GL_FRAGMENT_SHADER }) {
    const auto shader = glCreateShader(stage);
    const char *source = stage == GL_VERTEX_SHADER ? vertex : fragment;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
      glDeleteShader(shader);
      glDeleteProgram(program);
      __android_log_print(ANDROID_LOG_ERROR, "YuriGLES", "Shader: %s", log);
      throw std::runtime_error(log);
    }
    glAttachShader(program, shader);
    glDeleteShader(shader);
  }
  glLinkProgram(program);
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok) {
    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
    glDeleteProgram(program);
    __android_log_print(ANDROID_LOG_ERROR, "YuriGLES", "Link: %s", log);
    throw std::runtime_error(log);
  }
  return program;
}

/** 创建边缘钳制的线性采样纹理。 */
GLuint texture_2d() {
  GLuint id = 0;
  glGenTextures(1, &id);
  glBindTexture(GL_TEXTURE_2D, id);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  return id;
}

/** 纹理和帧缓冲成对复用，句柄只属于创建它的上下文。 */
struct Buffer {
  GLuint fbo = 0;     // 帧缓冲
  GLuint texture = 0; // 颜色附件
  int width = 0;      // 宽度
  int height = 0;     // 高度

  /** 在所属上下文中回收资源。 */
  void release() {
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    *this = {};
  }

  /**
   * 按需调整颜色附件。
   * @param w 宽度
   * @param h 高度
   */
  void resize(const int w, const int h) {
    if (width == w && height == h && fbo) {
      return;
    }
    release();
    texture = texture_2d();
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
      release();
      throw std::runtime_error("GLES 离屏帧缓冲不完整");
    }
    width = w;
    height = h;
  }
};

/** 窗口的 Y 轴向上，纹理第 0 行则直接对应画布顶部。 */
struct Target {
  GLuint fbo;        // 目标帧缓冲
  int width, height; // 物理尺寸
  Rect bounds;       // 对应的画布区域
};

/** 每个 EGL 上下文独占一组 GL 对象，销毁上下文时由驱动统一回收。 */
class Renderer {
public:
  /** 初始化管线与固定顶点布局。 */
  Renderer();

  /**
   * 提交按画家顺序排列的批次。
   * @param target 目标表面
   * @param list 本帧绘制列表
   * @param stats 帧统计
   */
  void draw(const Target &target, const DrawList &list, profiling::FrameCounters &stats);

private:
  struct ImageEntry {
    std::weak_ptr<Image> owner; // 由画布决定图像寿命
    GLuint texture;             // 缓存的纹理
    GLuint query = 0;           // 外部图像的非黑采样查询
    bool pending = false;       // 查询结果尚未返回
    bool probe_again = false;   // 合并等待期间的新检测请求
    unsigned layer = 0;         // 图标数组中的采样编号，0 表示独立纹理
  };

  // 0 号单元留给字形图集、独立图层和场景，图片单元与片元着色器一一对应。
  static constexpr unsigned kImageUnits = 7;
  static constexpr unsigned kFirstLayer = 128, kLayersPerPage = 64;

  /** 同尺寸图标共用一个采样器，各层独立存放完整的 mipmap 链。 */
  struct IconPage {
    int side;               // 方形图标边长
    unsigned capacity;      // 最大层数
    GLuint texture = 0;     // 首次命中才分配
    std::uint64_t used = 0; // 在用层位图
  };

  struct QuadRun {
    std::size_t begin = 0, end = 0;                      // 原始批次区间，右端不包含
    GLsizei count = 0;                                   // 连续实例数
    std::array<const ImagePtr *, kImageUnits> images {}; // 引用本次提交内的图片
  };

  struct Layer {
    Buffer color;           // 图层
    Buffer scratch;         // 模糊中间纹理
    Target parent;          // 父目标
    const DrawBatch *batch; // 合成属性
    Rect bounds;            // 裁剪后的图层边界
  };

  ScenePass scenes_;
  GLuint quad_ = 0, mesh_ = 0, blur_ = 0; // 绘制管线
  GLuint external_ = 0;                   // 可选的外部纹理管线
  GLint external_view_ = -1, texture_matrix_ = -1;
  GLint probe_nonblack_ = -1;                            // 仅让非黑采样点通过遮挡查询
  GLint quad_view_ = -1, mesh_view_ = -1, pixel_ = -1;   // 坐标变换
  GLint step_ = -1, params_ = -1;                        // 模糊参数
  GLuint buffers_[3] {};                                 // 四边形、路径、合成实例
  GLuint vaos_[2] {};                                    // 四边形与路径顶点布局
  GLuint atlas_ = 0;                                     // 字形图集
  std::unordered_map<std::uint64_t, ImageEntry> images_; // 图片纹理缓存
  // 桌面常用的两档分辨率，含所有 mipmap 合计不超过 6.75 MiB。
  std::array<IconPage, 2> icons_ { { { 96, 48 }, { 192, 24 } } };
  std::array<std::uint64_t, kImageUnits> bound_images_ {}; // 独立图片单元的图像 ID
  std::vector<Layer> layers_;                              // 按嵌套深度复用的图层
  std::vector<QuadInstance> packed_;                       // 写入图片单元号的实例副本
  std::vector<QuadRun> runs_;                              // 可在同一次绘制中提交的相邻图元
  profiling::FrameCounters counters_ {};                   // 当前帧统计

  /** 同步字形脏区并回收过期图片。 */
  void sync_textures();

  /**
   * 首次使用图片时上传各级 mipmap。
   * @param image 预乘 RGBA 图片
   */
  GLuint image_texture(const ImagePtr &image);

  /**
   * 首次使用常用尺寸的图标时分配数组层，数组已满时沿用独立纹理。
   * @param image 非外部图片
   * @return 片元着色器使用的数组采样编号，0 表示需要独立单元
   */
  unsigned icon_layer(const ImagePtr &image);

  /**
   * 按原顺序合并图集与普通图片，不跨越外部纹理、图层或混合状态边界。
   * @param list 本帧只读绘制列表
   */
  void pack_quads(const DrawList &list);

  /**
   * 更新两条管线的画布变换。
   * @param target 当前渲染目标
   */
  void bind(const Target &target);

  /**
   * 只更新实例缓冲及起始偏移，复用 VAO 的属性布局。
   * @param buffer 实例缓冲
   * @param first 首个实例
   * @param count 实例数量
   * @param texture 采样纹理
   * @param external 是否采样外部纹理
   */
  void quads(GLuint buffer, GLuint first, GLsizei count, GLuint texture, bool external = false);

  /**
   * 在当前图层直接采样外部图像。
   * @param batch 外部图像批次
   * @param current 当前绘制目标
   */
  void external_image(const DrawBatch &batch, const Target &current);

  /**
   * 两次可分离高斯滤波。
   * @param layer 已绘制的图层
   * @param sigma 降采样后的标准差
   */
  void blur(Layer &layer, float sigma);
};

Renderer::Renderer() {
  using namespace shaders;
  quad_ = link_program(kQuadVertGlsl, kQuadFragGlsl);
  glUseProgram(quad_);
  constexpr GLint units[kImageUnits] { 1, 2, 3, 4, 5, 6, 7 };
  glUniform1iv(glGetUniformLocation(quad_, "u_images[0]"), kImageUnits, units);
  constexpr GLint pages[] { 8, 9 };
  glUniform1iv(glGetUniformLocation(quad_, "u_icons[0]"), 2, pages);
  bool direct = false;
  GLint extensions = 0;
  glGetIntegerv(GL_NUM_EXTENSIONS, &extensions);
  for (GLint i = 0; i < extensions; ++i) {
    const auto *name = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, i));
    if (!name) {
      continue;
    }
    if (std::string_view(name) == "GL_EXT_multisampled_render_to_texture") {
      direct = true;
    }
    if (std::string_view(name) != "GL_OES_EGL_image_external_essl3") {
      continue;
    }
    try {
      std::string fragment(kQuadFragGlsl);
      fragment.insert(fragment.find('\n') + 1, "#define EXTERNAL_IMAGE 1\n");
      external_ = link_program(kQuadVertGlsl, fragment.c_str());
      external_view_ = glGetUniformLocation(external_, "scale_offset");
      texture_matrix_ = glGetUniformLocation(external_, "texture_matrix");
      probe_nonblack_ = glGetUniformLocation(external_, "probe_nonblack");
    } catch (const std::runtime_error &) {
      // link_program 已记录驱动诊断。保留正常的桌面管线。
    }
  }
  mesh_ = link_program(kMeshVertGlsl, kMeshFragGlsl);
  blur_ = link_program(kBlurVertGlsl, kBlurFragGlsl);
  quad_view_ = glGetUniformLocation(quad_, "scale_offset");
  mesh_view_ = glGetUniformLocation(mesh_, "scale_offset");
  pixel_ = glGetUniformLocation(mesh_, "pixel_transform");
  step_ = glGetUniformLocation(blur_, "texel_step");
  params_ = glGetUniformLocation(blur_, "params");
  glGenBuffers(3, buffers_);
  glGenVertexArrays(2, vaos_);
  glBindVertexArray(vaos_[0]);
  // 位置、裁剪和 UV 用浮点格式，标志和颜色必须保留整数属性。
  for (GLuint i = 0; i < 3; ++i) {
    glVertexAttribFormat(i, 4, GL_FLOAT, GL_FALSE, i * 16);
  }
  glVertexAttribIFormat(3, 4, GL_UNSIGNED_INT, 48);
  for (GLuint i = 0; i < 4; ++i) {
    glEnableVertexAttribArray(i);
    glVertexAttribBinding(i, 0);
  }
  glVertexBindingDivisor(0, 1);
  glBindVertexArray(vaos_[1]);
  glBindVertexBuffer(0, buffers_[1], 0, sizeof(PathVertex));
  glVertexAttribFormat(0, 2, GL_FLOAT, GL_FALSE, 0);
  glVertexAttribIFormat(1, 1, GL_UNSIGNED_INT, 8);
  glVertexAttribFormat(2, 4, GL_FLOAT, GL_FALSE, 12);
  glVertexAttribFormat(3, 4, GL_FLOAT, GL_FALSE, 28);
  glVertexAttribFormat(4, 1, GL_FLOAT, GL_FALSE, 44);
  for (GLuint i = 0; i < 5; ++i) {
    glEnableVertexAttribArray(i);
    glVertexAttribBinding(i, 0);
  }
  if (const auto error = glGetError(); error != GL_NO_ERROR) {
    throw std::runtime_error(std::format("GLES 3.1 顶点布局初始化失败，GL 错误 {:#x}", error));
  }
  if (direct) {
    scenes_.load_msaa_extension();
  }
  __android_log_print(
    ANDROID_LOG_INFO, "YuriGLES", "GLES 3.1 vertex binding, MSAA texture extension=%d", direct
  );
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::sync_textures() {
  std::erase_if(images_, [this](const auto &item) {
    if (!item.second.owner.expired()) {
      return false;
    }
    if (item.second.query) {
      glDeleteQueries(1, &item.second.query);
    }
    if (item.second.texture) {
      glDeleteTextures(1, &item.second.texture);
    }
    if (item.second.layer) {
      const auto index = item.second.layer - kFirstLayer;
      icons_[index / kLayersPerPage].used &= ~(std::uint64_t { 1 } << (index % kLayersPerPage));
    }
    return true;
  });
  auto &atlas = global_glyph_atlas();
  const auto dirty = atlas.take_dirty_band();
  const auto width = atlas.width();
  if (!atlas_) {
    atlas_ = texture_2d();
    glTexImage2D(
      GL_TEXTURE_2D,
      0,
      GL_R8,
      width,
      atlas.height(),
      0,
      GL_RED,
      GL_UNSIGNED_BYTE,
      atlas.pixels().data()
    );
    counters_.upload_bytes += atlas.pixels().size();
  } else if (dirty) {
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glTexSubImage2D(
      GL_TEXTURE_2D,
      0,
      0,
      dirty->y,
      width,
      dirty->height,
      GL_RED,
      GL_UNSIGNED_BYTE,
      atlas.pixels().data() + dirty->y * width
    );
    counters_.upload_bytes += dirty->height * width;
  }
}

GLuint Renderer::image_texture(const ImagePtr &image) {
  // 三维材质也可能引用已进入图标数组的图片，按需为它保留独立的二维视图。
  auto &entry = images_.try_emplace(image->id(), ImageEntry { image, 0 }).first->second;
  if (entry.texture) {
    return entry.texture;
  }
  const auto texture = texture_2d();
  const auto levels = std::max(1u, image->level_count());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
  if (levels > 1) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  }
  for (unsigned i = 0; i < levels; ++i) {
    std::uint32_t w = 0, h = 0;
    const auto bytes = image->level(i, &w, &h);
    glTexImage2D(GL_TEXTURE_2D, i, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
    counters_.upload_bytes += bytes.size();
  }
  entry.texture = texture;
  return texture;
}

unsigned Renderer::icon_layer(const ImagePtr &image) {
  // 同一图标数组共享完整的 mip 链，单层快照和遮罩使用独立纹理单元。
  if (image->width() != image->height() || image->level_count() <= 1u) {
    return 0;
  }
  if (const auto it = images_.find(image->id()); it != images_.end()) {
    return it->second.layer;
  }
  for (unsigned i = 0; i < icons_.size(); ++i) {
    auto &page = icons_[i];
    if (image->width() != page.side) {
      continue;
    }
    const auto layer = unsigned(std::countr_one(page.used));
    if (layer >= page.capacity) {
      return 0;
    }
    // 单元 8、9 由当前 EGL 上下文的图标数组独占，后续绘制无需再绑定。
    glActiveTexture(GL_TEXTURE8 + i);
    if (!page.texture) {
      glGenTextures(1, &page.texture);
      glBindTexture(GL_TEXTURE_2D_ARRAY, page.texture);
      glTexStorage3D(
        GL_TEXTURE_2D_ARRAY, image->level_count(), GL_RGBA8, page.side, page.side, page.capacity
      );
      if (glGetError() != GL_NO_ERROR) {
        glDeleteTextures(1, &page.texture);
        page.texture = 0;
        page.capacity = 0;
        glActiveTexture(GL_TEXTURE0);
        return 0;
      }
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      ++counters_.texture_switches;
    }
    for (unsigned level = 0; level < image->level_count(); ++level) {
      std::uint32_t w = 0, h = 0;
      const auto bytes = image->level(level, &w, &h);
      glTexSubImage3D(
        GL_TEXTURE_2D_ARRAY, level, 0, 0, layer, w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data()
      );
      counters_.upload_bytes += bytes.size();
    }
    glActiveTexture(GL_TEXTURE0);
    page.used |= std::uint64_t { 1 } << layer;
    const auto selector = kFirstLayer + i * kLayersPerPage + layer;
    images_.emplace(image->id(), ImageEntry { .owner = image, .texture = 0, .layer = selector });
    return selector;
  }
  return 0;
}

void Renderer::pack_quads(const DrawList &list) {
  const auto batches = list.batches();
  const auto instances = list.quads();
  packed_.assign(instances.begin(), instances.end());
  runs_.clear();
  // 图层或场景会切断合批，但不会占用图片单元。整帧按首次出现顺序保留槽位。
  std::array<const Image *, kImageUnits> assigned {};
  for (std::size_t i = 0; i < batches.size(); ++i) {
    const auto &batch = batches[i];
    const bool image =
      batch.kind == BatchKind::QuadImage && batch.image && !batch.image->external();
    if (!image && batch.kind != BatchKind::QuadAtlas) {
      continue;
    }
    if (runs_.empty() || runs_.back().end != i) {
      runs_.push_back({ .begin = i });
    }
    if (image) {
      auto selector = icon_layer(batch.image);
      if (!selector) {
        unsigned slot = 0;
        while (slot < kImageUnits && assigned[slot] && assigned[slot] != batch.image.get()) {
          ++slot;
        }
        if (slot == kImageUnits) {
          // 超出整帧容量后，只能覆盖当前绘制尚未引用的槽位。
          slot = 0;
          while (slot < kImageUnits && runs_.back().images[slot]) {
            ++slot;
          }
          if (slot == kImageUnits) {
            runs_.push_back({ .begin = i });
            slot = 0;
          }
        }
        assigned[slot] = batch.image.get();
        runs_.back().images[slot] = &batch.image;
        selector = slot + 1;
      }
      // type_clip 的 8..15 位未使用。只改本地副本，保留半径和非对称圆角。
      for (auto &quad : std::span(packed_).subspan(batch.first, batch.count)) {
        quad.type_clip |= selector << 8;
      }
    }
    runs_.back().end = i + 1;
    runs_.back().count += batch.count;
  }
}

void Renderer::bind(const Target &t) {
  glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
  glViewport(0, 0, t.width, t.height);
  const float sx = 2.f / t.bounds.width(), sy = (t.fbo ? 2.f : -2.f) / t.bounds.height();
  const float ox = -1.f - t.bounds.left * sx, oy = (t.fbo ? -1.f : 1.f) - t.bounds.top * sy;
  if (external_) {
    glUseProgram(external_);
    glUniform4f(external_view_, sx, sy, ox, oy);
  }
  glUseProgram(mesh_);
  glUniform4f(mesh_view_, sx, sy, ox, oy);
  glUniform4f(
    pixel_,
    t.bounds.width() / t.width,
    (t.fbo ? 1.f : -1.f) * t.bounds.height() / t.height,
    t.bounds.left,
    t.fbo ? t.bounds.top : t.bounds.bottom
  );
  glUseProgram(quad_);
  glUniform4f(quad_view_, sx, sy, ox, oy);
}

void Renderer::quads(
  const GLuint buffer,
  const GLuint first,
  const GLsizei count,
  const GLuint texture,
  const bool external
) {
  glUseProgram(external ? external_ : quad_);
  glBindVertexArray(vaos_[0]);
  glBindVertexBuffer(0, buffer, first * sizeof(QuadInstance), sizeof(QuadInstance));
  glBindTexture(external ? GL_TEXTURE_EXTERNAL_OES : GL_TEXTURE_2D, texture);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count);
  ++counters_.texture_switches;
  ++counters_.draw_calls;
}

void Renderer::external_image(const DrawBatch &batch, const Target &current) {
  using Frame = Image::External::Frame;
  const auto &source = *batch.image->external();
  auto [entry, fresh] = images_.try_emplace(batch.image->id(), ImageEntry { batch.image, 0 });
  auto &image = entry->second;
  auto &texture = image.texture;
  // attachToGLContext 需要一个尚未绑定的纹理名，由上下文的图片缓存统一回收。
  if (fresh && external_) {
    glGenTextures(1, &texture);
  }
  // 每个纹理单独查询，首帧确认后可在本次 acquire 直接返回 Draw。
  if (image.pending) {
    GLuint ready = 0;
    glGetQueryObjectuiv(image.query, GL_QUERY_RESULT_AVAILABLE, &ready);
    if (ready) {
      GLuint visible = 0;
      glGetQueryObjectuiv(image.query, GL_QUERY_RESULT, &visible);
      image.pending = false;
      source.sampled(visible != 0);
    }
  }
  std::array<float, 16> matrix {};
  const auto frame = source.acquire(texture, fresh, matrix);
  if (!texture) {
    return;
  }
  if (frame == Frame::Probe || frame == Frame::DrawAndProbe) {
    image.probe_again = true;
  }
  if (image.pending) {
    source.request_frame();
  }
  if (frame == Frame::Skip && !image.probe_again) {
    return;
  }
  glUseProgram(external_);
  glUniformMatrix4fv(texture_matrix_, 1, GL_FALSE, matrix.data());
  if (image.probe_again && !image.pending && source.sampled && source.request_frame) {
    // 直接在当前目标上检测 8×8 个采样点。禁用颜色写入，避免切换帧缓冲和同步读回。
    constexpr int kSize = 8;
    if (!image.query) {
      glGenQueries(1, &image.query);
    }
    glViewport(0, 0, kSize, kSize);
    glUniform4f(external_view_, 2.f, 2.f, -1.f, -1.f);
    glUniform1i(probe_nonblack_, 1);
    const QuadInstance q { .bounds = { 0, 0, 1, 1 },
                           .clip_rect = { 0, 0, 1, 1 },
                           .uv_rect = { 0, 0, 1, 1 },
                           .color = colors::white,
                           .type_clip = pack_type_clip(PrimitiveType::Image, 0) };
    glBindBuffer(GL_ARRAY_BUFFER, buffers_[2]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(q), &q, GL_STREAM_DRAW);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glBeginQuery(GL_ANY_SAMPLES_PASSED, image.query);
    quads(buffers_[2], 0, 1, texture, true);
    glEndQuery(GL_ANY_SAMPLES_PASSED);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUniform1i(probe_nonblack_, 0);
    bind(current);
    image.pending = true;
    image.probe_again = false;
    source.request_frame();
  }
  if (frame == Frame::Draw || frame == Frame::DrawAndProbe) {
    quads(buffers_[0], batch.first, batch.count, texture, true);
  }
}

void Renderer::blur(Layer &layer, const float sigma) {
  const auto &a = layer.color;
  auto &b = layer.scratch;
  b.resize(a.width, a.height);
  glDisable(GL_BLEND);
  glUseProgram(blur_);
  glBindVertexArray(0);
  glUniform4f(params_, std::min(36.f, std::ceil(3.f * sigma)), sigma, 0, 0);
  for (int pass = 0; pass < 2; ++pass) {
    glBindFramebuffer(GL_FRAMEBUFFER, pass ? a.fbo : b.fbo);
    glBindTexture(GL_TEXTURE_2D, pass ? b.texture : a.texture);
    glUniform4f(step_, 1.f / a.width, 1.f / a.height, pass ? 0.f : 1.f, pass ? 1.f : 0.f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++counters_.draw_calls;
  }
  glEnable(GL_BLEND);
}

void Renderer::draw(const Target &target, const DrawList &list, profiling::FrameCounters &stats) {
  counters_ = {};
  sync_textures();
  scenes_.prepare(list, counters_, link_program, [this](const ImagePtr &image) {
    return image_texture(image);
  });
  pack_quads(list);
  const auto instances = std::span<const QuadInstance>(packed_);
  const auto vertices = list.mesh_vertices();
  counters_.quad_count = instances.size();
  counters_.mesh_vertices = vertices.size();
  counters_.upload_bytes += instances.size_bytes() + vertices.size_bytes();
  const auto upload = [](const GLuint buffer, const auto data) {
    if (data.empty()) {
      return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, data.size_bytes(), data.data(), GL_STREAM_DRAW);
  };
  upload(buffers_[0], instances);
  upload(buffers_[1], vertices);
  auto current = target;
  bind(current);
  const auto color = list.clear_color();
  const float alpha = color_alpha(color) / 255.f;
  glClearColor(
    color_red(color) * alpha / 255.f,
    color_green(color) * alpha / 255.f,
    color_blue(color) * alpha / 255.f,
    alpha
  );
  glClear(GL_COLOR_BUFFER_BIT);
  std::size_t depth = 0;
  unsigned skip = 0;
  const auto finish = [&] {
    auto &layer = layers_[--depth];
    const auto &batch = *layer.batch;
    const auto &bounds = layer.bounds;
    const float sigma = batch.sigma * layer.color.width / bounds.width();
    if (sigma >= 0.25f) {
      blur(layer, sigma);
    }
    current = layer.parent;
    bind(current);
    const auto clip = batch.clip.intersect(target.bounds);
    const QuadInstance q { .bounds = { bounds.left, bounds.top, bounds.right, bounds.bottom },
                           .clip_rect = { clip.left, clip.top, clip.right, clip.bottom },
                           .uv_rect = { 0, 0, 1, 1 },
                           .color = with_alpha_f(colors::white, batch.alpha),
                           .type_clip = pack_type_clip(PrimitiveType::Image, batch.clip_radius),
                           .flags = batch.clip_flags };
    upload(buffers_[2], std::span { &q, 1 });
    counters_.upload_bytes += sizeof(q);
    quads(buffers_[2], 0, 1, layer.color.texture);
  };
  const auto batches = list.batches();
  auto run = runs_.begin();
  for (std::size_t i = 0; i < batches.size(); ++i) {
    const auto &batch = batches[i];
    if (run != runs_.end() && i == run->begin) {
      if (!skip) {
        bool switched = false;
        for (unsigned slot = 0; slot < kImageUnits; ++slot) {
          if (!run->images[slot]) {
            continue;
          }
          const auto &picture = *run->images[slot];
          if (bound_images_[slot] == picture->id()) {
            continue;
          }
          glActiveTexture(GL_TEXTURE1 + slot);
          glBindTexture(GL_TEXTURE_2D, image_texture(picture));
          bound_images_[slot] = picture->id();
          switched = true;
          ++counters_.texture_switches;
        }
        if (switched) {
          glActiveTexture(GL_TEXTURE0);
        }
        quads(buffers_[0], batch.first, run->count, atlas_);
      }
      i = run->end - 1;
      ++run;
      continue;
    }
    if (skip) {
      if (batch.kind == BatchKind::BeginLayer) {
        ++skip;
      }
      if (batch.kind == BatchKind::EndLayer) {
        --skip;
      }
      continue;
    }
    switch (batch.kind) {
      case BatchKind::BeginLayer: {
        const auto bounds = batch.bounds.intersect(target.bounds);
        if (bounds.is_empty() || batch.alpha <= 0 || batch.clip.is_empty()) {
          skip = 1;
          break;
        }
        float scale = 1;
        while (scale < 8 && batch.sigma / scale > 12) {
          scale *= 2;
        }
        const int w = std::max(1, int(std::ceil(bounds.width() / scale)));
        const int h = std::max(1, int(std::ceil(bounds.height() / scale)));
        if (layers_.size() == depth) {
          layers_.emplace_back();
        }
        auto &layer = layers_[depth++];
        layer.color.resize(w, h);
        layer.parent = current;
        layer.batch = &batch;
        layer.bounds = bounds;
        current = { layer.color.fbo, w, h, bounds };
        bind(current);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        ++counters_.layer_count;
        counters_.layer_pixels += std::uint64_t(w) * h;
        break;
      }
      case BatchKind::EndLayer:
        if (depth) {
          finish();
        }
        break;
      case BatchKind::QuadScene:
        quads(buffers_[0], batch.first, batch.count, scenes_.texture(batch));
        break;
      case BatchKind::Mesh:
        glBindVertexArray(vaos_[1]);
        glUseProgram(mesh_);
        glDrawArrays(GL_TRIANGLES, batch.first, batch.count);
        ++counters_.draw_calls;
        break;
      case BatchKind::Erase:
        // 擦除把目标像素连同 alpha 一起清零；恢复预乘 alpha 混合，后续批次不受影响。
        glBlendFunc(GL_ZERO, GL_ZERO);
        quads(buffers_[0], batch.first, batch.count, atlas_);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
      default:
        if (batch.image && batch.image->external()) {
          external_image(batch, current);
          break;
        }
        quads(
          buffers_[0], batch.first, batch.count, batch.image ? image_texture(batch.image) : atlas_
        );
        break;
    }
  }
  while (depth) {
    finish();
  }
  stats = counters_;
}

/** 在窗口与离屏表面之间共享上下文，窗口重建时保留纹理缓存。 */
struct Context {
  EGLDisplay display = EGL_NO_DISPLAY; // EGL 显示连接
  EGLConfig config {};                 // RGBA8 表面格式
  EGLContext context = EGL_NO_CONTEXT; // ES 3.1 及以上的上下文
  EGLSurface pbuffer = EGL_NO_SURFACE; // 无窗口时的离屏表面
  std::unique_ptr<Renderer> renderer;  // GPU 资源
  std::string adapter;                 // 驱动名称
  unsigned generation = 0;             // 上下文代数

  /** 初始化支持窗口和离屏渲染的 EGL 配置。 */
  void init() {
    display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(display, nullptr, nullptr)) {
      throw std::runtime_error("无法初始化 EGL");
    }
    constexpr EGLint kConfig[] = {
      EGL_SURFACE_TYPE,
      EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
      EGL_RENDERABLE_TYPE,
      EGL_OPENGL_ES3_BIT_KHR,
      EGL_RED_SIZE,
      8,
      EGL_GREEN_SIZE,
      8,
      EGL_BLUE_SIZE,
      8,
      EGL_ALPHA_SIZE,
      8,
      EGL_NONE
    };
    EGLint count = 0;
    if (!eglChooseConfig(display, kConfig, &config, 1, &count) || !count) {
      throw std::runtime_error("未找到 GLES 3.1 RGBA8 配置");
    }
    constexpr EGLint kSize[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };
    pbuffer = eglCreatePbufferSurface(display, config, kSize);
    if (!pbuffer || !activate(pbuffer)) {
      throw std::runtime_error("无法创建 GLES 3.1 上下文");
    }
    detach();
  }

  /** 解除当前线程对表面的占用。 */
  void detach() {
    if (context && eglGetCurrentContext() == context) {
      eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
  }

  /** 释放上下文及其全部 GL 对象。 */
  void reset() {
    detach();
    renderer.reset();
    if (context) {
      eglDestroyContext(display, context);
    }
    context = EGL_NO_CONTEXT;
  }

  /**
   * 激活目标表面，上下文丢失后按需重建。
   * @param surface 窗口或离屏 EGL 表面
   */
  bool activate(EGLSurface surface) {
    if (!context) {
      constexpr EGLint kAttrs[] = {
        EGL_CONTEXT_MAJOR_VERSION_KHR, 3, EGL_CONTEXT_MINOR_VERSION_KHR, 1, EGL_NONE
      };
      context = eglCreateContext(display, config, EGL_NO_CONTEXT, kAttrs);
      if (!context) {
        __android_log_print(
          ANDROID_LOG_ERROR, "YuriGLES", "eglCreateContext ES 3.1: 0x%x", eglGetError()
        );
        return false;
      }
      ++generation;
    }
    if (eglGetCurrentContext() != context || eglGetCurrentSurface(EGL_DRAW) != surface) {
      if (!eglMakeCurrent(display, surface, surface, context)) {
        const auto error = eglGetError();
        __android_log_print(ANDROID_LOG_ERROR, "YuriGLES", "eglMakeCurrent: 0x%x", error);
        if (error == EGL_CONTEXT_LOST) {
          reset();
        }
        return false;
      }
    }
    if (!renderer) {
      // 初次创建和上下文丢失重建时都校验实际版本，防止驱动忽略次版本请求。
      GLint major = 0, minor = 0;
      glGetIntegerv(GL_MAJOR_VERSION, &major);
      glGetIntegerv(GL_MINOR_VERSION, &minor);
      if (major < 3 || (major == 3 && minor < 1)) {
        throw std::runtime_error(std::format("需要 GLES 3.1 或以上，当前为 {}.{}", major, minor));
      }
      adapter = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
      __android_log_print(
        ANDROID_LOG_INFO,
        "YuriGLES",
        "%s / %s / %s",
        glGetString(GL_VENDOR),
        adapter.c_str(),
        glGetString(GL_VERSION)
      );
      renderer = std::make_unique<Renderer>();
    }
    return true;
  }

  /** 释放独占的上下文与离屏表面。 */
  ~Context() {
    reset();
    if (pbuffer) {
      eglDestroySurface(display, pbuffer);
    }
    if (display) {
      eglTerminate(display);
    }
  }
};

/** Android 原生窗口呈现。 */
class WindowSurface final : public Swapchain {
public:
  /**
   * 保存独立的窗口引用，防止原生窗口在 EGL 表面之前释放。
   * @param ctx 设备上下文
   * @param desc 交换链描述
   */
  WindowSurface(std::shared_ptr<Context> ctx, const SwapchainDesc &desc) :
    ctx_(std::move(ctx)), window_(static_cast<ANativeWindow *>(desc.window.window)),
    mode_(desc.present_mode) {
    if (desc.window.kind != NativeWindowHandle::Kind::Android || !window_) {
      throw std::invalid_argument("缺少 Android 原生窗口");
    }
    ANativeWindow_acquire(window_);
    recreate(desc.width, desc.height);
  }

  /** 先断开 EGL，再释放原生窗口。 */
  ~WindowSurface() override {
    release();
    ANativeWindow_release(window_);
  }

  /** 根据原生窗口尺寸重建表面，保留可用的上下文。 */
  void recreate(const std::uint32_t w, const std::uint32_t h) override {
    width_ = w ? w : ANativeWindow_getWidth(window_);
    height_ = h ? h : ANativeWindow_getHeight(window_);
    if (!surface_) {
      surface_ = eglCreateWindowSurface(ctx_->display, ctx_->config, window_, nullptr);
      if (!surface_) {
        __android_log_print(
          ANDROID_LOG_ERROR, "YuriGLES", "eglCreateWindowSurface: 0x%x", eglGetError()
        );
      }
    }
    pending_interval_ = true;
  }

  /** 绑定窗口表面。 */
  Canvas *begin_frame(bool) override {
    if (!surface_ || !ctx_->activate(surface_)) {
      release();
      return nullptr;
    }
    if (pending_interval_) {
      eglSwapInterval(ctx_->display, mode_ == PresentMode::Immediate ? 0 : 1);
      pending_interval_ = false;
    }
    canvas_.begin(float(width_), float(height_));
    return &canvas_;
  }

  /** 合成画布内容并呈现，丢失上下文时请求重建。 */
  bool end_frame(bool) override {
    if (!surface_ || !ctx_->activate(surface_)) {
      release();
      return true;
    }
    const auto started = profiling::now_microseconds();
    ctx_->renderer->draw(
      { 0, int(width_), int(height_), Rect::make_wh(float(width_), float(height_)) },
      canvas_.draw_list(),
      counters_
    );
    const auto submitted = profiling::now_microseconds();
    if (eglSwapBuffers(ctx_->display, surface_)) {
      const auto presented = profiling::now_microseconds();
      counters_.present_us = static_cast<std::uint32_t>(presented - submitted);
      if (presented - started >= 25'000 && presented - last_slow_log_ >= 1'000'000) {
        last_slow_log_ = presented;
        __android_log_print(
          ANDROID_LOG_INFO,
          "YuriGLES",
          "Slow frame: draw=%.2f ms swap=%.2f ms draws=%u",
          (submitted - started) / 1000.,
          counters_.present_us / 1000.,
          counters_.draw_calls
        );
      }
      if (first_) {
        __android_log_print(
          ANDROID_LOG_INFO,
          "YuriGLES",
          "First frame %ux%u, draws=%u, GL error=0x%x",
          width_,
          height_,
          counters_.draw_calls,
          glGetError()
        );
        first_ = false;
      }
      return false;
    }
    const auto error = eglGetError();
    __android_log_print(ANDROID_LOG_ERROR, "YuriGLES", "eglSwapBuffers: 0x%x", error);
    if (error == EGL_CONTEXT_LOST) {
      ctx_->reset();
    }
    release();
    return true;
  }

  std::uint32_t width() const noexcept override {
    return width_;
  }

  std::uint32_t height() const noexcept override {
    return height_;
  }

  void set_present_mode(const PresentMode mode) override {
    mode_ = mode;
    pending_interval_ = true;
  }

  float take_gpu_frame_ms() noexcept override {
    return -1.f;
  }

private:
  /** 解除渲染线程绑定并销毁表面。 */
  void release() {
    if (!surface_) {
      return;
    }
    if (eglGetCurrentSurface(EGL_DRAW) == surface_) {
      ctx_->detach();
    }
    eglDestroySurface(ctx_->display, surface_);
    surface_ = EGL_NO_SURFACE;
  }

  std::shared_ptr<Context> ctx_;                // 设备上下文
  Canvas canvas_;                               // 窗口复用的画布
  ANativeWindow *window_;                       // 原生窗口
  EGLSurface surface_ = EGL_NO_SURFACE;         // 窗口表面
  PresentMode mode_;                            // 呈现策略
  std::uint32_t width_ = 0, height_ = 0;        // 画布尺寸
  bool pending_interval_ = true, first_ = true; // 需更新交换间隔、记录首帧
  std::uint64_t last_slow_log_ = 0;             // 慢帧日志限频，微秒
};

/** 预乘 RGBA8 离屏目标，纹理首行对应画布顶部。 */
class Offscreen final : public OffscreenTarget {
public:
  /**
   * 延迟到首帧分配附件。
   * @param ctx 渲染上下文
   * @param w 宽度
   * @param h 高度
   */
  Offscreen(std::shared_ptr<Context> ctx, const std::uint32_t w, const std::uint32_t h) :
    ctx_(std::move(ctx)), w_(w), h_(h) {
    if (!w || !h) {
      throw std::invalid_argument("离屏尺寸必须大于 0");
    }
  }

  ~Offscreen() override {
    if (ctx_->context && generation_ == ctx_->generation && ctx_->activate(ctx_->pbuffer)) {
      buffer_.release();
    }
  }

  Canvas *begin_frame() override {
    canvas_.begin(float(w_), float(h_));
    return &canvas_;
  }

  void submit(bool) override {
    if (!ctx_->activate(ctx_->pbuffer)) {
      throw std::runtime_error("GLES 离屏上下文不可用");
    }
    if (generation_ != ctx_->generation) {
      buffer_ = {};
      generation_ = ctx_->generation;
    }
    buffer_.resize(w_, h_);
    profiling::FrameCounters stats {};
    ctx_->renderer->draw(
      { buffer_.fbo, int(w_), int(h_), Rect::make_wh(float(w_), float(h_)) },
      canvas_.draw_list(),
      stats
    );
    glFlush();
  }

  void wait_idle() override {
    if (ctx_->activate(ctx_->pbuffer)) {
      glFinish();
    }
  }

  bool readback_rgba(void *dst, const std::size_t stride) override {
    if (
      !dst || stride < w_ * 4ull || !buffer_.fbo || !ctx_->activate(ctx_->pbuffer)
      || generation_ != ctx_->generation
    ) {
      return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, buffer_.fbo);
    const auto row = std::size_t(w_) * 4;
    if (stride == row) {
      glReadPixels(0, 0, w_, h_, GL_RGBA, GL_UNSIGNED_BYTE, dst);
    } else {
      std::vector<std::uint8_t> pixels(row * h_);
      glReadPixels(0, 0, w_, h_, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
      for (unsigned y = 0; y < h_; ++y) {
        std::memcpy(static_cast<std::uint8_t *>(dst) + y * stride, pixels.data() + y * row, row);
      }
    }
    return glGetError() == GL_NO_ERROR;
  }

  bool readback_bgra(void *dst, const std::size_t stride) override {
    if (!readback_rgba(dst, stride)) {
      return false;
    }
    for (unsigned y = 0; y < h_; ++y) {
      auto *row = static_cast<std::uint8_t *>(dst) + y * stride;
      for (unsigned x = 0; x < w_; ++x) {
        std::swap(row[4 * x], row[4 * x + 2]);
      }
    }
    return true;
  }

  std::uint32_t width() const noexcept override {
    return w_;
  }

  std::uint32_t height() const noexcept override {
    return h_;
  }

  float take_gpu_frame_ms() noexcept override {
    return -1.f;
  }

private:
  std::shared_ptr<Context> ctx_; // 设备上下文
  std::uint32_t w_, h_;          // 目标尺寸
  unsigned generation_ = 0;      // 附件所属的上下文
  Buffer buffer_;                // 颜色附件
  Canvas canvas_;                // 复用的画布
};

/** Android OpenGL ES 3.1 渲染设备。 */
class Device final : public RenderDevice {
public:
  Device() {
    ctx_->init();
  }

  BackendType backend_type() const noexcept override {
    return BackendType::OpenGLES3;
  }

  bool request_recovery() override {
    ctx_->reset();
    return true;
  }

  std::string_view adapter_name() const noexcept override {
    return ctx_->adapter;
  }

  std::unique_ptr<Swapchain> create_swapchain(const SwapchainDesc &desc) override {
    return std::make_unique<WindowSurface>(ctx_, desc);
  }

  std::unique_ptr<OffscreenTarget>
  create_offscreen_target(const std::uint32_t w, const std::uint32_t h, std::uint32_t) override {
    return std::make_unique<Offscreen>(ctx_, w, h);
  }

  void wait_idle() override {
    if (ctx_->activate(ctx_->pbuffer)) {
      glFinish();
    }
  }

private:
  std::shared_ptr<Context> ctx_ = std::make_shared<Context>(); // 窗口和离屏目标共享同一个上下文
};

/** 创建 Android OpenGL ES 3.1 渲染设备。 */
export std::unique_ptr<RenderDevice> create_gles_device() {
  return std::make_unique<Device>();
}

} // namespace yuri::graphics::rhi::gles
