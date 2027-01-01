// 同设备的离屏 3D pass。颜色解析为普通 SRV，不经过 staging 或 CPU。
export module yuri.graphics.rhi.dx11:scene_pass;

import :shaders;
import win32;
import std;
import yuri.graphics.scene;
import yuri.graphics.canvas;
import yuri.graphics.types;
import yuri.profiling;

export namespace yuri::graphics::rhi::dx11 {

class ScenePass final {
  using Buffer = win32::ComPtr<win32::ID3D11Buffer>;
  using Texture = win32::ComPtr<win32::ID3D11Texture2D>;
  using View = win32::ID3D11ShaderResourceView;

  struct Target {
    Texture color, msaa, depth;
    win32::ComPtr<win32::ID3D11RenderTargetView> rtv;
    win32::ComPtr<win32::ID3D11DepthStencilView> dsv;
    win32::ComPtr<View> srv;
    unsigned w = 0, h = 0, samples = 0;
    std::weak_ptr<const scene::Frame> rendered;
  };

  struct Geometry {
    std::weak_ptr<const scene::Mesh> owner;
    Buffer vertices, indices;
  };

  win32::ID3D11Device *device_ = nullptr; // 所属 Dx11DeviceCore 保证生命周期
  win32::ID3D11DeviceContext *context_ = nullptr;
  win32::ComPtr<win32::ID3D11VertexShader> vs_;
  win32::ComPtr<win32::ID3D11PixelShader> ps_;
  win32::ComPtr<win32::ID3D11InputLayout> layout_;
  win32::ComPtr<win32::ID3D11RasterizerState> raster_;
  win32::ComPtr<win32::ID3D11DepthStencilState> depth_[2];
  std::vector<Target> slots_;
  std::unordered_map<const DrawBatch *, View *> views_;
  std::unordered_map<const scene::Mesh *, Geometry> meshes_;
  Buffer uniforms_, instances_;
  std::size_t capacity_ = 0;
  scene::Prepared work_;

  static void check(win32::HRESULT hr) {
    if (win32::failed(hr)) {
      throw std::runtime_error(std::format("DX11 三维资源失败 0x{:08x}", std::uint32_t(hr)));
    }
  }

  Buffer buffer(unsigned bind, std::size_t bytes, const void *data = nullptr) {
    if (bytes == 0 || bytes > 0x7fffffff) {
      throw std::length_error("三维缓冲大小非法");
    }
    win32::D3D11_BUFFER_DESC desc {};
    desc.ByteWidth = static_cast<unsigned>(bytes);
    desc.BindFlags = bind;
    desc.Usage = data ? win32::D3D11_USAGE_IMMUTABLE : win32::D3D11_USAGE_DYNAMIC;
    desc.CPUAccessFlags = data ? 0u : unsigned(win32::D3D11_CPU_ACCESS_WRITE);
    win32::D3D11_SUBRESOURCE_DATA initial {};
    initial.pSysMem = data;
    Buffer result;
    check(device_->CreateBuffer(&desc, data ? &initial : nullptr, result.put()));
    return result;
  }

  void upload(const Buffer &dst, const void *data, std::size_t bytes) {
    win32::D3D11_MAPPED_SUBRESOURCE mapped {};
    check(context_->Map(dst.get(), 0, win32::D3D11_MAP_WRITE_DISCARD, 0, &mapped));
    std::memcpy(mapped.pData, data, bytes);
    context_->Unmap(dst.get(), 0);
  }

  void init() {
    const auto &vs = shaders::kSceneVertDxbc;
    const auto &ps = shaders::kSceneFragDxbc;
    check(device_->CreateVertexShader(vs.data(), vs.size(), nullptr, vs_.put()));
    check(device_->CreatePixelShader(ps.data(), ps.size(), nullptr, ps_.put()));
    constexpr auto f4 = win32::DXGI_FORMAT_R32G32B32A32_FLOAT;
    constexpr auto f3 = win32::DXGI_FORMAT_R32G32B32_FLOAT;
    constexpr auto pv = win32::D3D11_INPUT_PER_VERTEX_DATA;
    constexpr auto pi = win32::D3D11_INPUT_PER_INSTANCE_DATA;
    constexpr win32::D3D11_INPUT_ELEMENT_DESC elements[] {
      { "POSITION", 0, f3, 0, 0, pv, 0 },
      { "NORMAL", 0, f3, 0, 12, pv, 0 },
      { "COLOR", 0, f4, 0, 24, pv, 0 },
      { "TEXCOORD", 0, f4, 0, 40, pv, 0 },
      { "TEXCOORD", 1, win32::DXGI_FORMAT_R32G32_FLOAT, 0, 56, pv, 0 },
      { "TEXCOORD", 2, f4, 1, 0, pi, 1 },
      { "TEXCOORD", 3, f4, 1, 16, pi, 1 },
      { "TEXCOORD", 4, f4, 1, 32, pi, 1 },
      { "COLOR", 1, f4, 1, 48, pi, 1 },
      { "TEXCOORD", 5, f4, 1, 64, pi, 1 }
    };
    check(device_->CreateInputLayout(elements, 10, vs.data(), vs.size(), layout_.put()));
    win32::D3D11_RASTERIZER_DESC raster {};
    raster.FillMode = win32::D3D11_FILL_SOLID;
    raster.CullMode = win32::D3D11_CULL_NONE;
    raster.DepthClipEnable = raster.MultisampleEnable = win32::kTrue;
    check(device_->CreateRasterizerState(&raster, raster_.put()));
    for (unsigned i = 0; i < 2; ++i) {
      win32::D3D11_DEPTH_STENCIL_DESC z {};
      z.DepthEnable = win32::kTrue;
      z.DepthFunc = win32::D3D11_COMPARISON_LESS_EQUAL;
      z.DepthWriteMask = i ? win32::D3D11_DEPTH_WRITE_MASK_ZERO : win32::D3D11_DEPTH_WRITE_MASK_ALL;
      check(device_->CreateDepthStencilState(&z, depth_[i].put()));
    }
    uniforms_ = buffer(win32::D3D11_BIND_CONSTANT_BUFFER, sizeof(scene::Uniforms));
  }

  static constexpr auto kColor = win32::DXGI_FORMAT_R8G8B8A8_UNORM;
  static constexpr auto kDepth = win32::DXGI_FORMAT_D24_UNORM_S8_UINT;

  unsigned sample_count(unsigned requested) const {
    for (unsigned n : { 4u, 2u }) {
      if (n > requested) {
        continue;
      }
      win32::UINT c = 0, z = 0;
      if (
        !win32::failed(device_->CheckMultisampleQualityLevels(kColor, n, &c))
        && !win32::failed(device_->CheckMultisampleQualityLevels(kDepth, n, &z)) && c && z
      ) {
        return n;
      }
    }
    return 1;
  }

  Target target(unsigned w, unsigned h, unsigned count) {
    Target t;
    t.w = w;
    t.h = h;
    t.samples = count;
    win32::D3D11_TEXTURE2D_DESC desc {};
    desc.Width = w;
    desc.Height = h;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = kColor;
    desc.Usage = win32::D3D11_USAGE_DEFAULT;
    desc.BindFlags = win32::D3D11_BIND_RENDER_TARGET | win32::D3D11_BIND_SHADER_RESOURCE;
    check(device_->CreateTexture2D(&desc, nullptr, t.color.put()));
    check(device_->CreateShaderResourceView(t.color.get(), nullptr, t.srv.put()));
    desc.SampleDesc.Count = count;
    if (count > 1) {
      desc.BindFlags = win32::D3D11_BIND_RENDER_TARGET;
      check(device_->CreateTexture2D(&desc, nullptr, t.msaa.put()));
    }
    check(device_->CreateRenderTargetView(
      count > 1 ? t.msaa.get() : t.color.get(), nullptr, t.rtv.put()
    ));
    desc.Format = kDepth;
    desc.BindFlags = win32::D3D11_BIND_DEPTH_STENCIL;
    check(device_->CreateTexture2D(&desc, nullptr, t.depth.put()));
    check(device_->CreateDepthStencilView(t.depth.get(), nullptr, t.dsv.put()));
    return t;
  }

  const Geometry &geometry(const scene::MeshPtr &mesh) {
    if (const auto it = meshes_.find(mesh.get()); it != meshes_.end()) {
      return it->second;
    }
    const auto vb = mesh->vertices.size() * sizeof(scene::Vertex);
    const auto ib = mesh->indices.size() * sizeof(std::uint32_t);
    Geometry g { mesh,
                 buffer(win32::D3D11_BIND_VERTEX_BUFFER, vb, mesh->vertices.data()),
                 buffer(win32::D3D11_BIND_INDEX_BUFFER, ib, mesh->indices.data()) };
    work_.stats.upload_bytes += vb + ib;
    return meshes_.emplace(mesh.get(), std::move(g)).first->second;
  }

  template <typename Lookup>
  void paint(
    Target &t,
    const scene::Frame &frame,
    win32::ID3D11BlendState *blend,
    win32::ID3D11SamplerState *sampler,
    Lookup &lookup
  ) {
    work_.prepare(frame, t.w, t.h, t.samples);
    auto *ctx = context_;
    ctx->OMSetRenderTargets(1, t.rtv.address_of(), t.dsv.get());
    const auto horizon = frame.light.horizon;
    const float clear[4] { horizon.x, horizon.y, horizon.z, 1 };
    ctx->ClearRenderTargetView(t.rtv.get(), clear);
    ctx->ClearDepthStencilView(t.dsv.get(), win32::D3D11_CLEAR_DEPTH, 1.f, 0);
    win32::D3D11_VIEWPORT vp { 0, 0, float(t.w), float(t.h), 0, 1 };
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(raster_.get());
    ctx->VSSetShader(vs_.get(), nullptr, 0);
    ctx->PSSetShader(ps_.get(), nullptr, 0);
    ctx->IASetInputLayout(layout_.get());
    ctx->IASetPrimitiveTopology(win32::D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->PSSetSamplers(0, 1, &sampler);
    upload(uniforms_, &work_.params, sizeof(scene::Uniforms));
    ctx->VSSetConstantBuffers(0, 1, uniforms_.address_of());
    ctx->PSSetConstantBuffers(0, 1, uniforms_.address_of());
    const auto bytes = work_.instances.size() * sizeof(scene::Instance);
    if (bytes > capacity_) {
      const auto size = std::max<std::size_t>(4096, std::bit_ceil(bytes));
      instances_ = buffer(win32::D3D11_BIND_VERTEX_BUFFER, size);
      capacity_ = size;
    }
    if (bytes) {
      upload(instances_, work_.instances.data(), bytes);
    }
    unsigned first = 0;
    int previous = -1;
    for (const auto *g : work_.order) {
      const auto &m = g->mesh;
      const auto &gpu = geometry(m);
      if (int(g->blend) != previous) {
        previous = int(g->blend);
        ctx->OMSetDepthStencilState(depth_[previous].get(), 0);
        ctx->OMSetBlendState(g->blend ? blend : nullptr, nullptr, 0xffffffffu);
      }
      View *texture = m->base_color ? lookup(m->base_color) : nullptr;
      ctx->PSSetShaderResources(0, 1, &texture);
      win32::ID3D11Buffer *streams[] { gpu.vertices.get(), instances_.get() };
      constexpr unsigned strides[] { sizeof(scene::Vertex), sizeof(scene::Instance) };
      constexpr unsigned offsets[] { 0, 0 };
      ctx->IASetVertexBuffers(0, 2, streams, strides, offsets);
      ctx->IASetIndexBuffer(gpu.indices.get(), win32::DXGI_FORMAT_R32_UINT, 0);
      const auto count = static_cast<unsigned>(g->instances.size());
      if (g->blend && m->single_layer) {
        // 先只写当前实例的最前深度。隐藏货箱后壁、内轮及交叠零件，避免多层透明叠实。
        ctx->OMSetRenderTargets(0, nullptr, t.dsv.get());
        ctx->OMSetDepthStencilState(depth_[0].get(), 0);
        ctx->PSSetShader(nullptr, nullptr, 0);
        ctx->DrawIndexedInstanced(static_cast<unsigned>(m->indices.size()), count, 0, 0, first);
        ctx->PSSetShader(ps_.get(), nullptr, 0);
        ctx->OMSetRenderTargets(1, t.rtv.address_of(), t.dsv.get());
        ctx->OMSetDepthStencilState(depth_[1].get(), 0);
        ++work_.stats.draws;
        work_.stats.triangles += (m->indices.size() / 3) * count;
      }
      ctx->DrawIndexedInstanced(static_cast<unsigned>(m->indices.size()), count, 0, 0, first);
      first += count;
    }
    View *empty = nullptr;
    ctx->PSSetShaderResources(0, 1, &empty);
    ctx->OMSetRenderTargets(0, nullptr, nullptr);
    ctx->IASetIndexBuffer(nullptr, win32::DXGI_FORMAT_R32_UINT, 0);
    win32::ID3D11Buffer *none = nullptr;
    constexpr unsigned zero = 0;
    ctx->IASetVertexBuffers(1, 1, &none, &zero, &zero);
    if (t.samples > 1) {
      ctx->ResolveSubresource(t.color.get(), 0, t.msaa.get(), 0, kColor);
    }
    frame.stats = work_.stats;
  }

public:
  template <typename Lookup>
  void prepare(
    win32::ID3D11Device *device,
    win32::ID3D11DeviceContext *context,
    win32::ID3D11BlendState *blend,
    win32::ID3D11SamplerState *sampler,
    const DrawList &list,
    profiling::FrameCounters &counters,
    Lookup lookup
  ) {
    device_ = device;
    context_ = context;
    views_.clear();
    std::erase_if(meshes_, [](const auto &e) {
      return e.second.owner.expired();
    });
    std::size_t used = 0;
    for (const auto &batch : list.batches()) {
      if (!batch.scene_frame) {
        continue;
      }
      if (!uniforms_) {
        init();
      }
      const auto &f = batch.scene_frame;
      const unsigned w = std::clamp(std::lround(batch.bounds.width()), 1L, 16384L);
      const unsigned h = std::clamp(std::lround(batch.bounds.height()), 1L, 16384L);
      if (used == slots_.size()) {
        slots_.emplace_back();
      }
      auto &t = slots_[used++];
      const auto samples = sample_count(f->samples);
      if (t.w != w || t.h != h || t.samples != samples) {
        t = target(w, h, samples);
      }
      if (t.rendered.lock() != f) {
        paint(t, *f, blend, sampler, lookup);
        t.rendered = f;
        counters.draw_calls += f->stats.draws;
        counters.upload_bytes += f->stats.upload_bytes;
      }
      views_.emplace(&batch, t.srv.get());
    }
    slots_.resize(used);
  }

  View *view(const DrawBatch &batch) const {
    return views_.at(&batch);
  }
};

} // namespace yuri::graphics::rhi::dx11
