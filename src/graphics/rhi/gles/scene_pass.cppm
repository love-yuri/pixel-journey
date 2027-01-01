// GLES 3.0 的离屏场景。对象只属于一个 EGL 上下文，不跨 generation 删除旧句柄。
module;
#include <GLES3/gl3.h>
#include <android/log.h>
export module yuri.graphics.rhi.gles:scene_pass;

import std;
import :shaders;
import yuri.graphics.scene;
import yuri.graphics.canvas;
import yuri.graphics.types;
import yuri.profiling;

namespace yuri::graphics::rhi::gles {

class ScenePass {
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

    bool attach(GLuint &buffer, GLenum type, GLenum format) {
      glGenRenderbuffers(1, &buffer);
      glBindRenderbuffer(GL_RENDERBUFFER, buffer);
      if (samples > 1) {
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format, w, h);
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

    bool allocate(int count, GLenum depth_format) {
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

    void resize(int width, int height, unsigned budget, int limit) {
      if (w == width && h == height && requested == budget && resolved) {
        return;
      }
      for (auto n : { 4, 2, 1 }) {
        if (n > limit || (n > 1 && unsigned(n) > budget)) {
          continue;
        }
        for (GLenum format : { GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT16 }) {
          Target next;
          next.w = width;
          next.h = height;
          next.requested = budget;
          if (next.allocate(n, format)) {
            release();
            *this = std::move(next);
            return;
          }
          next.release();
          glGetError(); // 清除当前候选格式的错误，再尝试较低规格。
        }
      }
      throw std::runtime_error("GLES 三维颜色/深度附件不可用");
    }
  };

  struct Geometry {
    std::weak_ptr<const scene::Mesh> owner;
    GLuint vao = 0, vb = 0, ib = 0;

    void release() {
      glDeleteVertexArrays(1, &vao);
      glDeleteBuffers(1, &vb);
      glDeleteBuffers(1, &ib);
    }
  };

  std::vector<Target> slots_;
  std::unordered_map<const DrawBatch *, GLuint> views_;
  std::unordered_map<const scene::Mesh *, Geometry> meshes_;
  scene::Prepared work_;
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
      g.owner = mesh;
      glGenVertexArrays(1, &g.vao);
      glBindVertexArray(g.vao);
      glGenBuffers(1, &g.vb);
      glGenBuffers(1, &g.ib);
      const auto vb = mesh->vertices.size() * sizeof(scene::Vertex);
      const auto ib = mesh->indices.size() * sizeof(std::uint32_t);
      glBindBuffer(GL_ARRAY_BUFFER, g.vb);
      glBufferData(GL_ARRAY_BUFFER, vb, mesh->vertices.data(), GL_STATIC_DRAW);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ib);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, ib, mesh->indices.data(), GL_STATIC_DRAW);
      work_.stats.upload_bytes += vb + ib;
      for (unsigned i = 0; i < 10; ++i) {
        glEnableVertexAttribArray(i);
      }
      constexpr unsigned sizes[] { 3, 3, 4, 4, 2 };
      constexpr std::uintptr_t offsets[] { 0, 12, 24, 40, 56 };
      for (unsigned i = 0; i < 5; ++i) {
        glVertexAttribPointer(
          i,
          sizes[i],
          GL_FLOAT,
          GL_FALSE,
          sizeof(scene::Vertex),
          reinterpret_cast<const void *>(offsets[i])
        );
        glVertexAttribDivisor(i + 5, 1);
      }
    } else {
      glBindVertexArray(g.vao);
    }
    // ES 3.0 没有 baseInstance，以属性地址指向本次合批的第一个实例。
    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    for (unsigned i = 0; i < 5; ++i) {
      const std::uintptr_t offset = first * sizeof(scene::Instance) + 16 * i;
      glVertexAttribPointer(
        i + 5,
        4,
        GL_FLOAT,
        GL_FALSE,
        sizeof(scene::Instance),
        reinterpret_cast<const void *>(offset)
      );
    }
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
    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    if (!work_.instances.empty()) {
      glBufferData(
        GL_ARRAY_BUFFER,
        work_.instances.size() * sizeof(scene::Instance),
        work_.instances.data(),
        GL_STREAM_DRAW
      );
    }
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_BLEND);
    std::size_t first = 0;
    bool blend = false;
    for (const auto *g : work_.order) {
      if (g->blend && !blend) {
        blend = true;
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      }
      const auto &m = g->mesh;
      glBindTexture(GL_TEXTURE_2D, m->base_color ? lookup(m->base_color) : 0);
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
    if (t.samples > 1) {
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, t.resolved);
      glBlitFramebuffer(0, 0, t.w, t.h, 0, 0, t.w, t.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    constexpr GLenum attachments[] { GL_DEPTH_ATTACHMENT, GL_COLOR_ATTACHMENT0 };
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, t.samples > 1 ? 2 : 1, attachments);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    f.stats = work_.stats;
  }

public:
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
        it->second.release();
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
      t.resize(w, h, f->samples, max_samples_);
      if (t.rendered.lock() != f) {
        paint(t, *f, lookup);
        t.rendered = f;
        counters.draw_calls += f->stats.draws;
        counters.upload_bytes += f->stats.upload_bytes;
      }
      views_.emplace(&batch, t.texture);
    }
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
