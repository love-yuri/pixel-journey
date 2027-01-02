//
// 样式阴影遮罩缓存与盒式模糊实现。
//

export module yuri.ui.style:shadow;

import std;
import yuri.graphics.types;
import :types;

export namespace yuri::ui::style::detail {

using graphics::ImagePtr;

/** 阴影遮罩缓存键。 */
struct ShadowKey {
  int width = 0;    // 图形宽度（像素）
  int height = 0;   // 图形高度（像素）
  int radius_q = 0; // 圆角半径（半像素单位）
  int sigma_q = 0;  // 模糊标准差（半像素单位）

  bool operator==(const ShadowKey &) const = default;
};

struct ShadowKeyHash {
  std::size_t operator()(const ShadowKey &key) const noexcept {
    std::uint64_t hash = static_cast<std::uint64_t>(key.width) * 73856093ull;
    hash ^= static_cast<std::uint64_t>(key.height) * 19349663ull;
    hash ^= static_cast<std::uint64_t>(key.radius_q) * 83492791ull;
    hash ^= static_cast<std::uint64_t>(key.sigma_q) * 2654435761ull;
    return static_cast<std::size_t>(hash);
  }
};

/** 阴影遮罩：白色预乘 RGBA 图像，绘制时用色调着色。 */
struct ShadowMask {
  graphics::ImagePtr image; // 遮罩图像
  float pad_px = 0.0f;      // 四周模糊留白（设备像素）
};

/** 对单通道浮点图执行一次水平盒式模糊。 */
void box_blur_horizontal(
  const std::vector<float> &src,
  std::vector<float> &dst,
  const int width,
  const int height,
  const int radius
) {
  const int window = radius * 2 + 1;
  const float inv = 1.0f / static_cast<float>(window);
  for (int y = 0; y < height; ++y) {
    const float *const row = src.data() + static_cast<std::size_t>(y) * width;
    float *const out = dst.data() + static_cast<std::size_t>(y) * width;
    float sum = 0.0f;
    for (int x = -radius; x <= radius; ++x) {
      if (x >= 0 && x < width) {
        sum += row[x];
      }
    }
    for (int x = 0; x < width; ++x) {
      out[x] = sum * inv;
      const int remove = x - radius;
      const int add = x + radius + 1;
      if (remove >= 0 && remove < width) {
        sum -= row[remove];
      }
      if (add >= 0 && add < width) {
        sum += row[add];
      }
    }
  }
}

/** 对单通道浮点图执行一次垂直盒式模糊。 */
void box_blur_vertical(
  const std::vector<float> &src,
  std::vector<float> &dst,
  const int width,
  const int height,
  const int radius
) {
  const int window = radius * 2 + 1;
  const float inv = 1.0f / static_cast<float>(window);
  for (int x = 0; x < width; ++x) {
    float sum = 0.0f;
    for (int y = -radius; y <= radius; ++y) {
      if (y >= 0 && y < height) {
        sum += src[static_cast<std::size_t>(y) * width + x];
      }
    }
    for (int y = 0; y < height; ++y) {
      dst[static_cast<std::size_t>(y) * width + x] = sum * inv;
      const int remove = y - radius;
      const int add = y + radius + 1;
      if (remove >= 0 && remove < height) {
        sum -= src[static_cast<std::size_t>(remove) * width + x];
      }
      if (add >= 0 && add < height) {
        sum += src[static_cast<std::size_t>(add) * width + x];
      }
    }
  }
}

/** 生成或读取阴影遮罩，按几何参数量化缓存，避免每帧重新模糊。 */
ShadowMask shadow_mask(
  const float width_px,
  const float height_px,
  const float radius_px,
  const float sigma_px
) {
  const int w = std::max(1, static_cast<int>(std::lround(width_px)));
  const int h = std::max(1, static_cast<int>(std::lround(height_px)));
  const int radius_q = std::max(0, static_cast<int>(std::lround(radius_px * 2.0f)));
  const int sigma_q = std::max(0, static_cast<int>(std::lround(sigma_px * 2.0f)));
  const float pad = sigma_q > 0 ? std::ceil(3.0f * static_cast<float>(sigma_q) * 0.5f) + 2.0f : 1.0f;
  const int pad_i = static_cast<int>(pad);
  ShadowKey key { .width = w, .height = h, .radius_q = radius_q, .sigma_q = sigma_q };

  struct CacheEntry {
    ShadowKey key;
    graphics::ImagePtr image;
    float pad;
  };
  thread_local std::unordered_map<ShadowKey, CacheEntry, ShadowKeyHash> cache;
  if (const auto it = cache.find(key); it != cache.end()) {
    return ShadowMask { it->second.image, it->second.pad };
  }

  const int out_w = w + pad_i * 2;
  const int out_h = h + pad_i * 2;
  const float half_w = static_cast<float>(w) * 0.5f;
  const float half_h = static_cast<float>(h) * 0.5f;
  const float radii = std::clamp(radius_q * 0.5f, 0.0f, std::min(half_w, half_h));
  std::vector<float> alpha(static_cast<std::size_t>(out_w) * out_h, 0.0f);
  const float center_x = static_cast<float>(out_w) * 0.5f;
  const float center_y = static_cast<float>(out_h) * 0.5f;
  for (int y = 0; y < out_h; ++y) {
    for (int x = 0; x < out_w; ++x) {
      const float px = static_cast<float>(x) + 0.5f - center_x;
      const float py = static_cast<float>(y) + 0.5f - center_y;
      const float qx = std::abs(px) - (half_w - radii);
      const float qy = std::abs(py) - (half_h - radii);
      const float outside = std::sqrt(
        std::max(qx, 0.0f) * std::max(qx, 0.0f) + std::max(qy, 0.0f) * std::max(qy, 0.0f)
      );
      const float inside = std::min(std::max(qx, qy), 0.0f);
      const float distance = outside + inside - radii;
      alpha[static_cast<std::size_t>(y) * out_w + x] = std::clamp(0.5f - distance, 0.0f, 1.0f);
    }
  }

  if (sigma_q > 0) {
    const float sigma = sigma_q * 0.5f;
    // 三次盒式模糊的方差和等于 r(r+1)，取 r(r+1) ≈ sigma²。
    const int radius = std::max(
      1, static_cast<int>(std::lround((std::sqrt(1.0f + 4.0f * sigma * sigma) - 1.0f) * 0.5f))
    );
    std::vector<float> temp(alpha.size(), 0.0f);
    for (int pass = 0; pass < 3; ++pass) {
      box_blur_horizontal(alpha, temp, out_w, out_h, radius);
      box_blur_vertical(temp, alpha, out_w, out_h, radius);
    }
  }

  std::vector<std::uint8_t> pixels(alpha.size() * 4u);
  for (std::size_t i = 0; i < alpha.size(); ++i) {
    const auto value = static_cast<std::uint8_t>(
      std::clamp(std::round(alpha[i] * 255.0f), 0.0f, 255.0f)
    );
    pixels[i * 4u] = value;
    pixels[i * 4u + 1u] = value;
    pixels[i * 4u + 2u] = value;
    pixels[i * 4u + 3u] = value;
  }
  auto image = graphics::Image::from_rgba(out_w, out_h, pixels, true);
  if (cache.size() > 256) {
    cache.clear();
  }
  cache.emplace(key, CacheEntry { key, image, pad });
  return ShadowMask { image, pad };
}

} // namespace yuri::ui::style::detail
