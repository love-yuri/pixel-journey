//
// StyleBox 绘制：宿主阴影、背景、伪元素与边框，全部只操作 Canvas。
//

export module yuri.ui.style:render;

import std;
import yuri.graphics;
import :types;
import :runtime;
import :shadow;

export namespace yuri::ui::style::detail {

using graphics::Canvas;
using graphics::Color;
using graphics::Paint;
using graphics::Rect;

/** 绘制一组圆角矩形的阴影，blur 大于零时使用缓存遮罩并按颜色着色。 */
void draw_shadows(
  Canvas &canvas,
  const Rect &rect,
  const std::vector<BoxShadow> &shadows,
  const float radius,
  const float opacity_scale,
  const float dpr
) {
  for (const auto &shadow : shadows) {
    Color color = scale_alpha(shadow.color, opacity_scale);
    if (!graphics::color_alpha(color)) {
      continue;
    }
    const float shadow_radius = radius > 0.0f ? std::max(0.0f, radius + shadow.spread) : 0.0f;
    const Rect shadow_rect = Rect::make_xywh(
      rect.left + shadow.offset_x - shadow.spread,
      rect.top + shadow.offset_y - shadow.spread,
      rect.width() + shadow.spread * 2.0f,
      rect.height() + shadow.spread * 2.0f
    );
    if (shadow.blur <= 0.0f) {
      if (graphics::color_alpha(color) > 0u) {
        Paint paint;
        paint.set_color(color);
        canvas.draw_round_rect(shadow_rect, shadow_radius, shadow_radius, paint);
      }
      continue;
    }
    const float sigma = shadow.blur * 0.5f * dpr;
    const ShadowMask mask = shadow_mask(
      shadow_rect.width() * dpr, shadow_rect.height() * dpr, shadow_radius * dpr, sigma
    );
    if (!mask.image) {
      continue;
    }
    const float pad_logical = mask.pad_px / dpr;
    const Rect dst = shadow_rect.make_outset(pad_logical, pad_logical);
    if (!mask.corner_x && !mask.corner_y) {
      canvas.draw_image_rect(mask.image, dst, color, 1.f);
      continue;
    }
    // 九切片的边缘按设备像素保留，直边与中心仅延展恒定区域。片间共享边界坐标。
    const auto split = [&](float a, float b, float fixed) {
      const float span = std::min((b - a) * .5f, fixed / dpr);
      return std::array { a, a + span, b - span, b };
    };
    const auto x = split(dst.left, dst.right, mask.corner_x);
    const auto y = split(dst.top, dst.bottom, mask.corner_y);
    const float u = mask.corner_x / static_cast<float>(mask.image->width());
    const float v = mask.corner_y / static_cast<float>(mask.image->height());
    const std::array us { 0.f, u, 1.f - u, 1.f }, vs { 0.f, v, 1.f - v, 1.f };
    for (int row = 0; row < 3; ++row) {
      if (y[row] >= y[row + 1]) {
        continue;
      }
      for (int col = 0; col < 3; ++col) {
        if (x[col] >= x[col + 1]) {
          continue;
        }
        canvas.draw_image_uv(
          mask.image,
          Rect { us[col], vs[row], us[col + 1], vs[row + 1] },
          Rect { x[col], y[row], x[col + 1], y[row + 1] },
          color
        );
      }
    }
  }
}

/** 绘制宿主阴影与背景。 */
void draw_host_surface(
  Canvas &canvas,
  const Rect &bounds,
  const VisualState &host,
  const float dpr,
  const float opacity
) {
  draw_shadows(
    canvas,
    bounds,
    host.shadows,
    host.radius,
    opacity * std::clamp(host.brightness, 0.0f, 4.0f),
    dpr
  );

  if (host.gradient != nullptr && !host.gradient->stops.empty()) {
    if (near(host.brightness, 1.0f)) {
      canvas.draw_linear_gradient(
        bounds, host.radius, host.radius, host.gradient->angle, host.gradient->stops, opacity
      );
    } else {
      std::vector<graphics::GradientStop> stops = host.gradient->stops;
      for (auto &stop : stops) {
        stop.color = brighten_color(stop.color, host.brightness);
      }
      canvas.draw_linear_gradient(
        bounds, host.radius, host.radius, host.gradient->angle, stops, opacity
      );
    }
  } else if (graphics::color_alpha(host.background) > 0u) {
    Paint paint;
    paint.set_color(scale_alpha(brighten_color(host.background, host.brightness), opacity));
    canvas.draw_round_rect(bounds, host.radius, host.radius, paint);
  }
}

/** 绘制伪元素：绝对定位、变换、阴影与背景。 */
void draw_decoration(
  Canvas &canvas,
  const DecorationStyle &decoration,
  const VisualState &visual,
  const float parent_width,
  const float parent_height,
  const float host_radius,
  const float dpr
) {
  if (!decoration.present) {
    return;
  }
  const Rect rect = resolve_decoration_rect(visual, parent_width, parent_height);
  if (rect.is_empty()) {
    return;
  }
  const float radius = decoration.inherit_radius ? host_radius : visual.radius;
  canvas.save();
  apply_css_transform(canvas, rect, visual.transform);
  draw_shadows(canvas, rect, visual.shadows, radius, visual.opacity, dpr);
  if (visual.gradient != nullptr && !visual.gradient->stops.empty()) {
    std::vector<graphics::GradientStop> stops = visual.gradient->stops;
    if (!near(visual.brightness, 1.0f)) {
      for (auto &stop : stops) {
        stop.color = brighten_color(stop.color, visual.brightness);
      }
    }
    canvas.draw_linear_gradient(
      rect, radius, radius, visual.gradient->angle, stops, visual.opacity
    );
  } else if (graphics::color_alpha(visual.background) > 0u) {
    Paint paint;
    paint.set_color(
      scale_alpha(brighten_color(visual.background, visual.brightness), visual.opacity)
    );
    canvas.draw_round_rect(rect, radius, radius, paint);
  }
  canvas.restore();
}

/** 绘制宿主边框，描边位于控件边界内侧。 */
void draw_host_border(
  Canvas &canvas,
  const Rect &bounds,
  const VisualState &host,
  const float opacity
) {
  if (host.border_width <= 0.0f || graphics::color_alpha(host.border_color) == 0u) {
    return;
  }
  Paint paint;
  paint.set_style(graphics::PaintStyle::Stroke);
  paint.set_stroke_width(host.border_width);
  paint.set_color(scale_alpha(brighten_color(host.border_color, host.brightness), opacity));
  const float inset = host.border_width * 0.5f;
  canvas.draw_round_rect(
    bounds.make_inset(inset, inset),
    std::max(0.0f, host.radius - inset),
    std::max(0.0f, host.radius - inset),
    paint
  );
}

} // namespace yuri::ui::style::detail
