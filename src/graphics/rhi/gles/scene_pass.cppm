// GLES 3.1 的离屏场景。对象只属于一个 EGL 上下文，不跨 generation 删除旧句柄。
module;
#include <EGL/egl.h>
#include <GLES3/gl31.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>
#include <cstddef>
export module yuri.graphics.rhi.gles:scene_pass;

import std;
import :shaders;
import yuri.graphics.scene;
import yuri.graphics.canvas;
import yuri.graphics.types;
import yuri.profiling;

namespace yuri::graphics::rhi::gles {

class ScenePass {
  /** 当前上下文中可选的直接多重采样纹理入口。 */
  struct Multisample {
    PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC texture = nullptr; // 颜色纹理
    PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC storage = nullptr;  // 多采样深度
  };

  struct Target {
    GLuint resolved = 0, draw = 0, texture = 0;
    GLuint color = 0, depth = 0;
    int w = 0, h = 0, samples = 0;
    unsigned requested = 0;
    std::weak_ptr<const scene::Frame> rendered;

    void release() {
      if (draw != resolved) {
        glDeleteFramebuffers(1, &draw);
      }
      glDeleteFramebuffers(1, &resolved);
      glDeleteTextures(1, &texture);
      glDeleteRenderbuffers(1, &color);
      glDeleteRenderbuffers(1, &depth);
      *this = {};
    }

    bool attach(GLuint &buffer, GLenum type, GLenum format, const Multisample *ext = nullptr) {
      glGenRenderbuffers(1, &buffer);
      glBindRenderbuffer(GL_RENDERBUFFER, buffer);
      if (samples > 1) {
        if (ext) {
          ext->storage(GL_RENDERBUFFER, samples, format, w, h);
        } else {
          glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format, w, h);
        }
        GLint actual = 0;
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &actual);
        if (actual != samples) {
          return false;
        }
      } else {
        glRenderbufferStorage(GL_RENDERBUFFER, format, w, h);
      }
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, type, GL_RENDERBUFFER, buffer);
      return glGetError() == GL_NO_ERROR;
    }

    bool allocate(int count, GLenum depth_format, const Multisample *ext) {
      samples = count;
      glGenTextures(1, &texture);
      glBindTexture(GL_TEXTURE_2D, texture);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
      glGenFramebuffers(1, &resolved);
      glBindFramebuffer(GL_FRAMEBUFFER, resolved);
      if (ext) {
        // 驱动可能将 2 倍采样向上取整，颜色与深度都必须满足本次采样预算。
        draw = resolved;
        ext->texture(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0, count);
        GLint actual = 0;
        glGetFramebufferAttachmentParameteriv(
          GL_FRAMEBUFFER,
          GL_COLOR_ATTACHMENT0,
          GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_SAMPLES_EXT,
          &actual
        );
        return glGetError() == GL_NO_ERROR && actual == count
               && attach(depth, GL_DEPTH_ATTACHMENT, depth_format, ext)
               && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
      }
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
      if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        return false;
      }
      if (count > 1) {
        glGenFramebuffers(1, &draw);
        glBindFramebuffer(GL_FRAMEBUFFER, draw);
        if (!attach(color, GL_COLOR_ATTACHMENT0, GL_RGBA8)) {
          return false;
        }
      } else {
        draw = resolved;
      }
      return attach(depth, GL_DEPTH_ATTACHMENT, depth_format)
             && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }

    void resize(int width, int height, unsigned budget, int limit, const Multisample &ext) {
      if (w == width && h == height && requested == budget && resolved) {
        return;
      }
      for (auto n : { 4, 2, 1 }) {
        if (n > limit || (n > 1 && unsigned(n) > budget)) {
          continue;
        }
        for (const bool direct : { true, false }) {
          if (direct && (n == 1 || !ext.texture || !ext.storage)) {
            continue;
          }
          for (GLenum format : { GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT16 }) {
            Target next;
            next.w = width;
            next.h = height;
            next.requested = budget;
            if (next.allocate(n, format, direct ? &ext : nullptr)) {
              if (!resolved || samples != n || (draw == resolved) != (next.draw == next.resolved)) {
                __android_log_print(
                  ANDROID_LOG_INFO,
                  "YuriGLES",
                  "Scene MSAA %d, resolve=%s",
                  n,
                  direct ? "implicit" :
                  n > 1  ? "blit" :
                           "none"
                );
              }
              release();
              *this = std::move(next);
              return;
            }
            next.release();
            glGetError(); // 不让失败的扩展探测影响标准 GLES 附件。
          }
        }
      }
      throw std::runtime_error("GLES 三维颜色/深度附件不可用");
    }
  };

  /** 无贴图四边形只需位置、着色模型与非预乘颜色，保留浮点透明度。 */
  struct FlatVertex {
    scene::Vec3 position;
    float mode;
    scene::Vec4 color;
  };

  static_assert(sizeof(FlatVertex) == 32);

  /** 保存该 VAO 实际持有的缓冲内容，缩短绘制区间时保留仍然有效的尾部。 */
  struct QuadStream {
    std::vector<FlatVertex> vertices; // 与 GPU 存储等长的镜像
    std::size_t indices = 0;          // 已上传的四边形索引前缀长度
    bool transparent = false;         // 分开回收道路和半透明轨迹

    /**
     * 只写回变化区间。绑定 VAO 时已恢复对应的索引缓冲。
     * @param vb 当前顶点缓冲
     * @param mesh 使用固定拓扑的四边形
     * @return 实际上传的字节数
     */
    std::size_t upload(const GLuint vb, const scene::Mesh &mesh) {
      std::size_t bytes = 0;
      if (mesh.indices.size() > indices) {
        indices = mesh.indices.size();
        bytes = indices * sizeof(std::uint32_t);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, bytes, mesh.indices.data(), GL_STATIC_DRAW);
      }
      const auto count = mesh.vertices.size();
      const bool grow = count > vertices.size();
      if (grow) {
        vertices.resize(count);
      }
      std::size_t begin = count, end = 0;
      for (std::size_t i = 0; i < count; ++i) {
        const auto &v = mesh.vertices[i];
        const FlatVertex next { v.position, v.surface.w, v.color };
        if (!grow && std::memcmp(&vertices[i], &next, sizeof(next)) == 0) {
          continue;
        }
        vertices[i] = next;
        begin = std::min(begin, i);
        end = i + 1;
      }
      if (!end) {
        return bytes;
      }
      glBindBuffer(GL_ARRAY_BUFFER, vb);
      const auto size = (end - begin) * sizeof(FlatVertex);
      if (end - begin == vertices.size()) {
        // 整段替换时让驱动重命名存储，避免等待上一帧的绘制完成。
        glBufferData(GL_ARRAY_BUFFER, size, vertices.data(), GL_STREAM_DRAW);
      } else {
        glBufferSubData(GL_ARRAY_BUFFER, begin * sizeof(FlatVertex), size, vertices.data() + begin);
      }
      return bytes + size;
    }
  };

  struct Geometry {
    std::weak_ptr<const scene::Mesh> owner;
    GLuint vao = 0, vb = 0, ib = 0;
    std::optional<QuadStream> stream; // 普通模型不保留 CPU 副本

    void release() {
      glDeleteVertexArrays(1, &vao);
      glDeleteBuffers(1, &vb);
      glDeleteBuffers(1, &ib);
    }
  };

  std::vector<Target> slots_;
  std::unordered_map<const DrawBatch *, GLuint> views_;
  std::unordered_map<const scene::Mesh *, Geometry> meshes_;
  std::vector<Geometry> spare_; // 同一上下文内回收的动态网格对象
  Multisample msaa_;            // 不跨上下文缓存扩展入口
  scene::Prepared work_;
  std::vector<scene::Instance> uploaded_; // 实例缓冲中的实际内容，按本上下文共享的缓冲比较
  GLuint program_ = 0, instances_ = 0;
  GLint uniforms_ = -1, max_samples_ = 1, max_size_ = 1;

  void init(GLuint (*link)(const char *, const char *)) {
    program_ = link(shaders::kSceneVertGlsl, shaders::kSceneFragGlsl);
    uniforms_ = glGetUniformLocation(program_, "u[0]");
    glGenBuffers(1, &instances_);
    glGetIntegerv(GL_MAX_SAMPLES, &max_samples_);
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &max_size_);
    GLint tex_size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &tex_size);
    max_size_ = std::min(max_size_, tex_size);
    __android_log_print(
      ANDROID_LOG_INFO, "YuriGLES", "3D max size %d, MSAA %d", max_size_, max_samples_
    );
  }

  void bind(const scene::MeshPtr &mesh, std::size_t first) {
    auto [it, fresh] = meshes_.try_emplace(mesh.get());
    auto &g = it->second;
    if (fresh) {
      const auto spare = std::ranges::find_if(spare_, [&](const Geometry &item) {
        return item.stream.has_value() == mesh->flat_quads
               && (!item.stream || item.stream->transparent == mesh->transparent);
      });
      if (spare != spare_.end()) {
        g = std::move(*spare);
        spare_.erase(spare);
      }
      const bool create = !g.vao;
      g.owner = mesh;
      if (create) {
        glGenVertexArrays(1, &g.vao);
        glGenBuffers(1, &g.vb);
        glGenBuffers(1, &g.ib);
      }
      glBindVertexArray(g.vao);
      if (create) {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ib);
        // 顶点和实例各占一个绑定点，切换实例批次时不必重设顶点格式。
        const auto attribute = [](const GLuint index, const GLint size, const GLuint offset) {
          glEnableVertexAttribArray(index);
          glVertexAttribFormat(index, size, GL_FLOAT, GL_FALSE, offset);
          glVertexAttribBinding(index, 0);
        };
        if (mesh->flat_quads) {
          g.stream.emplace().transparent = mesh->transparent;
          glBindVertexBuffer(0, g.vb, 0, sizeof(FlatVertex));
          attribute(0, 3, 0);
          attribute(2, 4, offsetof(FlatVertex, color));
          // unlit 与 ground 只读取 surface.w，前三个分量直接与位置共享。
          attribute(3, 4, 0);
        } else {
          glBindVertexBuffer(0, g.vb, 0, sizeof(scene::Vertex));
          attribute(0, 3, 0);
          attribute(1, 3, 12);
          attribute(2, 4, 24);
          attribute(3, 4, 40);
          attribute(4, 2, 56);
        }
        for (unsigned i = 0; i < 5; ++i) {
          glEnableVertexAttribArray(i + 5);
          glVertexAttribFormat(i + 5, 4, GL_FLOAT, GL_FALSE, 16 * i);
          glVertexAttribBinding(i + 5, 1);
        }
        glVertexBindingDivisor(1, 1);
      }
      if (g.stream) {
        work_.stats.upload_bytes += g.stream->upload(g.vb, *mesh);
      } else {
        const auto vb = mesh->vertices.size() * sizeof(scene::Vertex);
        const auto ib = mesh->indices.size() * sizeof(std::uint32_t);
        const auto usage = create ? GL_STATIC_DRAW : GL_STREAM_DRAW;
        glBindBuffer(GL_ARRAY_BUFFER, g.vb);
        glBufferData(GL_ARRAY_BUFFER, vb, mesh->vertices.data(), usage);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, ib, mesh->indices.data(), usage);
        work_.stats.upload_bytes += vb + ib;
      }
    } else {
      glBindVertexArray(g.vao);
    }
    glBindVertexBuffer(1, instances_, first * sizeof(scene::Instance), sizeof(scene::Instance));
  }

  template <typename Lookup>
  void paint(Target &t, const scene::Frame &f, Lookup &lookup) {
    work_.prepare(f, t.w, t.h, t.samples);
    glBindFramebuffer(GL_FRAMEBUFFER, t.draw);
    glViewport(0, 0, t.w, t.h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glClearDepthf(1);
    const auto sky = f.light.horizon;
    glClearColor(sky.x, sky.y, sky.z, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program_);
    glUniform4fv(uniforms_, 8, &work_.params.eye.x);
    const auto data = std::as_bytes(std::span(work_.instances));
    if (std::ranges::equal(data, std::as_bytes(std::span(uploaded_)))) {
      work_.stats.upload_bytes -= data.size();
    } else if (!data.empty()) {
      glBindBuffer(GL_ARRAY_BUFFER, instances_);
      glBufferData(GL_ARRAY_BUFFER, data.size(), data.data(), GL_STREAM_DRAW);
      uploaded_.swap(work_.instances);
    }
    // 图标上传和独立图片绑定结束时均已恢复单元 0，场景只在此单元采样。
    glDisable(GL_BLEND);
    std::size_t first = 0;
    bool blend = false;
    std::optional<GLuint> bound;
    for (const auto *g : work_.order) {
      if (g->blend && !blend) {
        blend = true;
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      }
      const auto &m = g->mesh;
      const GLuint texture = m->base_color ? lookup(m->base_color) : 0;
      if (bound != texture) {
        glBindTexture(GL_TEXTURE_2D, texture);
        bound = texture;
      }
      bind(m, first);
      if (g->blend && m->single_layer) {
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_TRUE);
        glDrawElementsInstanced(
          GL_TRIANGLES,
          GLsizei(m->indices.size()),
          GL_UNSIGNED_INT,
          nullptr,
          GLsizei(g->instances.size())
        );
        glDepthMask(GL_FALSE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        ++work_.stats.draws;
        work_.stats.triangles += (m->indices.size() / 3) * g->instances.size();
      }
      glDrawElementsInstanced(
        GL_TRIANGLES,
        GLsizei(m->indices.size()),
        GL_UNSIGNED_INT,
        nullptr,
        GLsizei(g->instances.size())
      );
      first += g->instances.size();
    }
    // 直接采样纹理在离开绘制目标时隐式解析，绝不能丢弃其颜色附件。
    const bool blit = t.draw != t.resolved;
    if (blit) {
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, t.resolved);
      glBlitFramebuffer(0, 0, t.w, t.h, 0, 0, t.w, t.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    constexpr GLenum attachments[] { GL_DEPTH_ATTACHMENT, GL_COLOR_ATTACHMENT0 };
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, blit ? 2 : 1, attachments);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    f.stats = work_.stats;
  }

public:
  /** 为已声明多采样纹理扩展的当前 EGL 上下文加载入口。 */
  void load_msaa_extension() {
    msaa_.texture = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC>(
      eglGetProcAddress("glFramebufferTexture2DMultisampleEXT")
    );
    msaa_.storage = reinterpret_cast<PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC>(
      eglGetProcAddress("glRenderbufferStorageMultisampleEXT")
    );
  }

  template <typename Lookup>
  void prepare(
    const DrawList &list,
    profiling::FrameCounters &counters,
    GLuint (*link)(const char *, const char *),
    Lookup lookup
  ) {
    views_.clear();
    for (auto it = meshes_.begin(); it != meshes_.end();) {
      if (it->second.owner.expired()) {
        spare_.push_back(std::move(it->second));
        it = meshes_.erase(it);
      } else {
        ++it;
      }
    }
    std::size_t used = 0;
    for (const auto &batch : list.batches()) {
      if (!batch.scene_frame) {
        continue;
      }
      if (!program_) {
        init(link);
      }
      const auto &f = batch.scene_frame;
      const int w = int(std::clamp(std::lround(batch.bounds.width()), 1L, long(max_size_)));
      const int h = int(std::clamp(std::lround(batch.bounds.height()), 1L, long(max_size_)));
      if (used == slots_.size()) {
        slots_.emplace_back();
      }
      auto &t = slots_[used++];
      t.resize(w, h, f->samples, max_samples_, msaa_);
      if (t.rendered.lock() != f) {
        paint(t, *f, lookup);
        t.rendered = f;
        counters.draw_calls += f->stats.draws;
        counters.upload_bytes += f->stats.upload_bytes;
      }
      views_.emplace(&batch, t.texture);
    }
    // 只复用本次提交需要的对象，离开场景后不囤积模型和道路缓冲。
    for (auto &geometry : spare_) {
      geometry.release();
    }
    spare_.clear();
    while (slots_.size() > used) {
      slots_.back().release();
      slots_.pop_back();
    }
  }

  GLuint texture(const DrawBatch &batch) const {
    return views_.at(&batch);
  }
};

} // namespace yuri::graphics::rhi::gles
