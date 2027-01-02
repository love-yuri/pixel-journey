// 复用 Vulkan 后端的图元布局和覆盖率算法，使用 GLSL ES 3.10。
export module yuri.graphics.rhi.gles:shaders;

namespace yuri::graphics::rhi::gles::shaders {

constexpr char kSceneVertGlsl[] = R"glsl(#version 310 es
precision highp float;
uniform vec4 u[8];
layout(location=0) in vec3 pos;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 color;
layout(location=3) in vec4 surface;
layout(location=4) in vec2 uv;
layout(location=5) in vec4 ax;
layout(location=6) in vec4 ay;
layout(location=7) in vec4 az;
layout(location=8) in vec4 tint;
layout(location=9) in vec4 channels;
out vec3 v_world;
out vec3 v_norm;
out vec4 v_col;
out vec4 v_surf;
out vec3 v_tex;
void main() {
  vec3 p = vec3(ax.w,ay.w,az.w) + ax.xyz*pos.x + ay.xyz*pos.y + az.xyz*pos.z;
  vec3 v = p - u[0].xyz;
  float z = dot(v,u[3].xyz);
  vec4 clipPos = vec4(dot(v,u[1].xyz)*u[1].w + z*u[4].x,
                          dot(v,u[2].xyz)*u[2].w + z*u[4].y, z*u[4].z+u[4].w,z);
  v_world = p;
  // 精简的四边形流不提供法线，也不参与光照。
  if (surface.w == 1.0 || surface.w == 3.0) {
    v_norm = vec3(0.0,1.0,0.0);
  } else {
    v_norm = normalize(ax.xyz*(normal.x/max(dot(ax.xyz,ax.xyz),0.000001))
                     + ay.xyz*(normal.y/max(dot(ay.xyz,ay.xyz),0.000001))
                     + az.xyz*(normal.z/max(dot(az.xyz,az.xyz),0.000001)));
  }
  v_col = color * tint;
  v_surf = surface;
  v_tex = vec3(uv,channels.w);
  if (surface.w >= 3.5 && surface.w < 6.5) {
    v_surf.z *= surface.w < 4.5 ? channels.x : (surface.w < 5.5 ? channels.y : channels.z);
  }
  gl_Position = vec4(clipPos.x,-clipPos.y,clipPos.z*2.0-clipPos.w,clipPos.w);
}
)glsl";

constexpr char kSceneFragGlsl[] = R"glsl(#version 310 es
precision highp float;
uniform vec4 u[8];
uniform highp sampler2D baseColor;
in vec3 v_world;
in vec3 v_norm;
in vec4 v_col;
in vec4 v_surf;
in vec3 v_tex;
out vec4 resultColor;
void main() {
  vec4 base = v_col;
  float cut = v_tex.z;
  if (cut >= 2.0) {
    vec4 mapColor = texture(baseColor,v_tex.xy);
    base *= vec4(mapColor.rgb/max(mapColor.a,0.0001),mapColor.a);
    cut -= 2.0;
  }
  if (cut > 0.0 && base.a < cut) discard;
  float mode = v_surf.w;
  vec3 view = u[0].xyz - v_world;
  float dist = length(view);
  vec3 V = view / max(dist,0.001);
  float fog = smoothstep(u[7].x,u[7].y,dist);
  vec3 rgb = base.rgb;
  if (mode > 1.5 && mode < 2.5) {
    vec2 q = abs(v_tex.xy*2.0-1.0);
    vec2 q2 = q*q;
    base.a *= 1.0-smoothstep(0.03,1.0,dot(q2,q2));
    base.a *= 1.0-fog;
  } else if (mode > 2.5 && mode < 3.5) {
    fog=max(fog,smoothstep(u[7].x,u[7].x+34.0,dist));
    float pool = exp(-0.014*dot(v_world.xz,v_world.xz));
    float sheen = pow(max(0.0,1.0-abs(V.y)),3.0);
    rgb += pool * vec3(0.018,0.032,0.050) + sheen*vec3(0.025,0.037,0.055);
  } else if (mode > 6.5) {
    vec3 N = normalize(v_norm);
    vec3 R = reflect(-V,N);
    float fresnel = 0.065 + 0.60*pow(1.0-clamp(dot(N,V),0.0,1.0),4.0);
    float sky = smoothstep(0.03,0.90,R.y);
    float pane = 1.0-smoothstep(0.02,0.35,abs(R.y+0.16*R.x-0.57));
    float high = smoothstep(0.60,1.0,R.y);
    float softbox = pow(max(dot(R,vec3(-0.38,0.87,0.31)),0.0),24.0);
    vec3 reflected = vec3(0.39,0.52,0.69)*(0.26 + 0.75*sky + 0.44*pane);
    rgb = base.rgb*(1.0-fresnel) + reflected*fresnel + vec3(0.87,0.91,1.0)*(0.12*softbox + 0.06*pane);
    rgb += vec3(0.93,0.93,0.94)*(0.29*high + 0.055*smoothstep(-0.23,0.26,R.y));
  } else if (mode < 0.5 || mode > 3.5) {
    vec3 N = normalize(v_norm);
    vec3 L = u[5].xyz;
    float diffuse = clamp(dot(N,L)*0.78+0.22,0.0,1.0);
    float sky = clamp(N.y*0.5+0.5,0.0,1.0);
    float rough = clamp(v_surf.x,0.04,1.0);
    float metal = v_surf.y;
    vec3 albedo = rgb*rgb;
    float ndv = clamp(dot(N,V),0.0,1.0);
    float rim = pow(1.0-ndv,3.0);
    float ndh = max(0.0,dot(N,normalize(V+L)));
    float spec = pow(ndh,mix(160.0,5.0,rough*rough));
    float refl = reflect(-V,N).y;
    float windowBand = smoothstep(-0.08,0.08,refl)*(1.0-smoothstep(0.1,0.48,refl));
    float gloss = (1.0-rough)*(1.0-rough);
    vec3 ambient = mix(vec3(0.43,0.47,0.60),vec3(1.06,1.07,1.16),sky);
    vec3 lit = albedo*(ambient*u[5].w + vec3(0.48,0.46,0.44)*diffuse);
    lit += (0.015 + gloss*0.63)*spec*mix(vec3(1.0,1.0,1.0),albedo,metal*0.6);
    lit += vec3(0.80,0.91,1.0)*(rim*(0.027+gloss*0.33)+windowBand*gloss*0.21);
    float stripLight = smoothstep(0.32,0.80,refl) * (1.0-smoothstep(0.81,0.97,refl));
    lit += vec3(0.78,0.90,1.0) * gloss*(0.40*stripLight+0.15*sky*sky*sky*rim);
    lit += albedo * v_surf.z;
    rgb = sqrt(max(lit,vec3(0.0,0.0,0.0)));
  }
  if (mode > 0.5 && mode < 1.5) fog=max(fog,smoothstep(u[7].x+3.0,u[7].x+31.0,dist));
  rgb = mix(rgb,u[6].rgb,fog);
  resultColor = vec4(clamp(rgb,0.0,1.0)*base.a,base.a);
}
)glsl";

constexpr char kQuadVertGlsl[] = R"glsl(#version 310 es
precision highp float;
precision highp int;
precision highp sampler2D;

uniform vec4 scale_offset;

layout(location = 0) in vec4 in_bounds;    // (x0, y0, x1, y1)，旋转图元时为 (cx, cy, 半宽, 半高)
layout(location = 1) in vec4 in_clip_rect; // (cx0, cy0, cx1, cy1) 像素空间裁剪矩形
layout(location = 2) in vec4 in_uv_rect;   // 纹理坐标、线段端点或旋转图元的局部坐标轴
// in_meta：x=argb, y=(stroke16<<16)|radius16, z=(clip_r16<<16)|type8, w=四角裁剪相对半径
layout(location = 3) in uvec4 in_meta;

// 只有 v_local 逐片元插值，其余全部 flat，减少图元设置阶段的插值开销
out vec2 v_local;
flat out vec4 v_color;
flat out vec4 v_shape;
flat out vec4 v_clip_info;
flat out vec4 v_extra;
flat out uint v_type;
flat out vec4 v_axes;
flat out uint v_clip_flags;

vec4 unpack_premul_argb(uint c) {
  float a = float((c >> 24u) & 0xFFu) * (1.0 / 255.0);
  float r = float((c >> 16u) & 0xFFu) * (1.0 / 255.0);
  float g = float((c >>  8u) & 0xFFu) * (1.0 / 255.0);
  float b = float( c         & 0xFFu) * (1.0 / 255.0);
  return vec4(r * a, g * a, b * a, a);
}

void main() {
  uint prim_type = in_meta.z & 0xFFu;
  float radius = float(in_meta.y & 0xFFFFu) * 0.0625;
  float stroke_w = float((in_meta.y >> 16u) & 0xFFFFu) * 0.0625;
  float clip_radius = float((in_meta.z >> 16u) & 0xFFFFu) * 0.0625;
  vec2 clip_center = (in_clip_rect.xy + in_clip_rect.zw) * 0.5;
  vec2 clip_half = (in_clip_rect.zw - in_clip_rect.xy) * 0.5;
  float half_stroke = stroke_w * 0.5;

  vec4 expanded = in_bounds;
  vec2 center = (in_bounds.xy + in_bounds.zw) * 0.5;
  vec2 size = max(in_bounds.zw - in_bounds.xy, vec2(1e-5));
  vec2 half_size = size * 0.5;
  vec4 shape = vec4(0.0);
  vec4 axes = vec4(0.0);
  vec2 uv = vec2(0.0);
  bool textured = false;
  bool line = false;

  if (prim_type == 6u || prim_type == 7u) {
    // 旋转矩形与椭圆：包围盒由两条局部坐标轴上的半长得到
    center = in_bounds.xy;
    half_size = in_bounds.zw;
    vec2 he = abs(half_size.x * in_uv_rect.xy) + abs(half_size.y * in_uv_rect.zw);
    expanded = vec4(center - he - 2.0 - half_stroke, center + he + 2.0 + half_stroke);
    shape = prim_type == 6u
      ? vec4(half_size, min(radius, min(half_size.x, half_size.y)), half_stroke)
      : vec4(half_size, 0.0, half_stroke);
    axes = in_uv_rect;
  } else if (prim_type == 8u) {
    // 线性渐变：bounds=(中心, 横向半轴)，uv_rect=(纵向半轴, 渐变方向系数)
    center = in_bounds.xy;
    vec2 ax = in_bounds.zw;
    vec2 ay = in_uv_rect.xy;
    vec2 he = abs(ax) + abs(ay);
    expanded = vec4(center - he - 2.0, center + he + 2.0);
    shape = vec4(radius, 0.0, 0.0, 0.0);
    axes = vec4(ax, ay);
    uv = in_uv_rect.zw;
  } else if (prim_type == 9u) {
    // 圆形遮罩复用原有的四个轴参数。局部坐标始终是相对于图片原点的像素值。
    center = in_bounds.xy;
    shape = vec4(1.0 / size, 0.0, 0.0);
    axes = in_uv_rect;
  } else if (prim_type == 2u || prim_type == 3u) {
    // 字形与图片：按包围盒插值纹理坐标，裁剪后不会拉伸；局部坐标相对包围盒原点
    uv = in_uv_rect.xy;
    center = in_bounds.xy;
    textured = true;
    vec2 span = max(in_uv_rect.zw - in_uv_rect.xy, vec2(1e-5));
    shape = vec4(in_uv_rect.xy, size / span);
  } else if (prim_type == 5u) {
    // 圆头线段：局部坐标相对线段起点，圆角裁剪也以起点为参考
    line = true;
    center = in_uv_rect.xy;
    vec2 dir = in_uv_rect.zw - in_uv_rect.xy;
    expanded = in_bounds + vec4(-1.5 - half_stroke, -1.5 - half_stroke, 1.5 + half_stroke, 1.5 + half_stroke);
    shape = vec4(dir, 1.0 / max(dot(dir, dir), 1e-6), half_stroke);
  } else {
    float pad = 0.0;
    if (prim_type == 0u) {
      pad = radius > 0.0 ? 1.0 : 0.0;
    } else if (prim_type == 1u) {
      pad = half_stroke + 1.0;
    } else if (prim_type == 4u) {
      pad = stroke_w > 0.0 ? half_stroke + 1.0 : 1.0;
    }
    expanded = in_bounds + vec4(-pad, -pad, pad, pad);
    shape = prim_type == 4u
      ? vec4(size.x * 0.5, 0.0, 0.0, half_stroke)
      : vec4(half_size, min(radius, min(half_size.x, half_size.y)), half_stroke);
  }

  v_type = prim_type;
  v_shape = shape;
  v_axes = axes;
  v_clip_flags = in_meta.w;
  // 圆角裁剪用到图形相对裁剪矩形中心的偏移
  v_clip_info = vec4(center - clip_center, clip_half);
  v_extra = vec4(uv, clip_radius, float((in_meta.z >> 8u) & 255u));
  v_color = unpack_premul_argb(in_meta.x);

  // 把包围盒夹到裁剪矩形内，被完全裁掉或面积为零的图元输出到视口外
  vec4 clamped = vec4(
    max(expanded.x, in_clip_rect.x),
    max(expanded.y, in_clip_rect.y),
    min(expanded.z, in_clip_rect.z),
    min(expanded.w, in_clip_rect.w)
  );
  v_local = vec2(0.0);
  if (clamped.x >= clamped.z || clamped.y >= clamped.w) {
    gl_Position = vec4(-2.0, -2.0, 0.0, 1.0);
    return;
  }

  // 圆角图片的外沿也会覆盖半个像素。只扩展由圆角裁剪限定的边，保留滚动视口的硬切口。
  // UV 仍按原图范围插值，越界采样由 ClampToEdge 复制边缘颜色。
  if (prim_type == 3u && clip_radius > 0.0) {
    uint corners = in_meta.w == 0u ? 0xFFFFFFFFu : in_meta.w;
    if (clamped.x == in_clip_rect.x && (corners & 0xFF0000FFu) != 0u) clamped.x -= 0.5;
    if (clamped.y == in_clip_rect.y && (corners & 0x0000FFFFu) != 0u) clamped.y -= 0.5;
    if (clamped.z == in_clip_rect.z && (corners & 0x00FFFF00u) != 0u) clamped.z += 0.5;
    if (clamped.w == in_clip_rect.w && (corners & 0xFFFF0000u) != 0u) clamped.w += 0.5;
  }

  vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
  vec2 pos = mix(clamped.xy, clamped.zw, corner);
  gl_Position = vec4(pos * scale_offset.xy + scale_offset.zw, 0.0, 1.0);

  if (textured) {
    v_local = mix(in_uv_rect.xy, in_uv_rect.zw, (pos - in_bounds.xy) / size);
  } else if (line) {
    v_local = pos - in_uv_rect.xy;
  } else {
    v_local = pos - center;
  }
}
)glsl";

constexpr char kQuadFragGlsl[] = R"glsl(#version 310 es
#ifdef EXTERNAL_IMAGE
#extension GL_OES_EGL_image_external_essl3 : require
#endif
precision highp float;
precision highp int;
precision highp sampler2D;

#ifdef EXTERNAL_IMAGE
uniform highp samplerExternalOES u_tex;
uniform mat4 texture_matrix;
uniform bool probe_nonblack;
#else
uniform sampler2D u_tex;
uniform sampler2D u_images[7];
uniform highp sampler2DArray u_icons[2];
#endif

in vec2 v_local;
flat in vec4 v_color;
flat in vec4 v_shape;
flat in vec4 v_clip_info;
flat in vec4 v_extra;
flat in uint v_type;
flat in vec4 v_axes;
flat in uint v_clip_flags;

layout(location = 0) out vec4 out_color;

float sd_rounded_box(vec2 p, vec2 half_size, float r) {
  vec2 q = abs(p) - (half_size - vec2(r));
  return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}

// 椭圆有向距离的一阶近似，圆时退化为精确值
float sd_ellipse(vec2 p, vec2 e) {
  vec2 size = max(e, vec2(1e-5));
  vec2 q = p / size;
  float k0 = length(q);
  if (k0 < 1e-6) {
    return -min(e.x, e.y);
  }
  float k1 = length(q / (k0 * size));
  return k0 * (k0 - 1.0) / max(k1, 1e-6);
}

// 圆角裁剪的覆盖率，v_extra.z 为最大裁剪半径，v_clip_flags 非零时按四角缩放；返回 1 表示不受圆角裁剪影响
float clip_coverage() {
  if (v_extra.z <= 0.0) {
    return 1.0;
  }
  vec2 p_rel;
  if (v_type == 2u || v_type == 3u) {
    // 纹理图元的局部坐标是 UV，先换回像素
    p_rel = v_clip_info.xy + (v_local - v_extra.xy) * v_shape.zw;
  } else {
    p_rel = v_local + v_clip_info.xy;
  }
  float radius = v_extra.z;
  // 裁剪框内侧的像素完全覆盖，只有靠近边缘时才需要求圆角距离。
  if (all(lessThanEqual(abs(p_rel), v_clip_info.zw - (radius + 0.71)))) return 1.0;
  if (v_clip_flags != 0u) {
    // 左上、右上、右下、左下依次对应字节 0~3，底边从右向左。
    uint shift = p_rel.y > 0.0 ? (p_rel.x > 0.0 ? 16u : 24u) : (p_rel.x > 0.0 ? 8u : 0u);
    radius *= float((v_clip_flags >> shift) & 0xFFu) * (1.0 / 255.0);
  }
  radius = min(radius, min(v_clip_info.z, v_clip_info.w));
  float cd = sd_rounded_box(p_rel, v_clip_info.zw, radius);
  // 斜向圆弧可能擦过距轮廓超过半像素的像素角，按半条对角线判断。
  if (cd >= 0.707107) {
    discard;
  }
  vec2 q = abs(p_rel) - (v_clip_info.zw - radius);
  float minor = min(q.x, q.y);
  if (radius >= 1.0 && minor > -0.5 && cd > -0.707107) {
    // 沿圆弧斜率较缓的方向分成四条，按圆方程求各条的覆盖长度，无需额外采样纹理。
    vec4 x = max(minor + vec4(-0.375, -0.125, 0.125, 0.375), 0.0);
    vec4 height = sqrt(max(radius * radius - x * x, 0.0));
    return dot(clamp(height - max(q.x, q.y) + 0.5, 0.0, 1.0), vec4(0.25));
  }
  return clamp(0.5 - cd, 0.0, 1.0);
}

void main() {
  if (v_type == 0u) {
    // 实心矩形：直角且无圆角裁剪时不做任何距离计算
    if (v_shape.z <= 0.0 && v_extra.z <= 0.0) {
      out_color = v_color;
      return;
    }
    float cov = clip_coverage();
    if (v_shape.z > 0.0) {
      float d = sd_rounded_box(v_local, v_shape.xy, v_shape.z);
      if (d >= 0.5) {
        discard;
      }
      cov *= clamp(0.5 - d, 0.0, 1.0);
    }
    out_color = v_color * cov;
    return;
  }

  if (v_type == 2u) {
    // R8 字形图集：完全透明的字形像素直接丢弃
    float cov = texture(u_tex, v_local).r;
    if (cov <= 0.002) {
      discard;
    }
    if (v_extra.z > 0.0) {
      cov *= clip_coverage();
    }
    out_color = v_color * cov;
    return;
  }

  if (v_type == 3u || v_type == 9u) {
    // 圆形遮罩保留像素坐标计算覆盖率，采样时和普通图片使用相同的合批槽位。
    vec2 uv = v_type == 9u ? v_local * v_shape.xy : v_local;
#ifdef EXTERNAL_IMAGE
    // 画布原点在左上。先转为 GL 纹理坐标，再应用生产者的裁切与方向变换。
    uv = (texture_matrix * vec4(uv.x, 1.0 - uv.y, 0.0, 1.0)).xy;
    vec4 texel = texture(u_tex, uv);
    // 与原来 RGBA8 缩略图的非零判断一致，遮挡查询只统计有颜色的采样点。
    if (probe_nonblack && all(lessThan(texel.rgb, vec3(0.5 / 255.0)))) discard;
#else
    // GLES 采样器数组使用常量下标。分支前计算梯度，保留每张图片原有的 mipmap 采样。
    vec2 dx = dFdx(uv);
    vec2 dy = dFdy(uv);
    vec4 texel;
    int slot = int(v_extra.w);
    if (slot >= 192) {
      texel = textureGrad(u_icons[1], vec3(uv, float(slot-192)), dx, dy);
    } else if (slot >= 128) {
      texel = textureGrad(u_icons[0], vec3(uv, float(slot-128)), dx, dy);
    } else switch (slot) {
      case 1: texel = textureGrad(u_images[0], uv, dx, dy); break;
      case 2: texel = textureGrad(u_images[1], uv, dx, dy); break;
      case 3: texel = textureGrad(u_images[2], uv, dx, dy); break;
      case 4: texel = textureGrad(u_images[3], uv, dx, dy); break;
      case 5: texel = textureGrad(u_images[4], uv, dx, dy); break;
      case 6: texel = textureGrad(u_images[5], uv, dx, dy); break;
      case 7: texel = textureGrad(u_images[6], uv, dx, dy); break;
      default: texel = textureGrad(u_tex, uv, dx, dy); break;
    }
#endif
    float cov = clip_coverage();
    if (v_type == 9u) {
      cov *= clamp((v_axes.z - length(v_local - v_axes.xy)) * v_axes.w + 0.5, 0.0, 1.0);
    }
    out_color = texel * v_color * cov;
    return;
  }

  if (v_type == 8u) {
    // 任意仿射线性渐变：反解局部归一化坐标，用 GPU 投影并采样色标查找表
    vec2 ax = v_axes.xy;
    vec2 ay = v_axes.zw;
    float det = ax.x * ay.y - ax.y * ay.x;
    if (abs(det) < 1.0e-12) {
      discard;
    }
    vec2 uvp = vec2(
      (ay.y * v_local.x - ay.x * v_local.y) / det,
      (-ax.y * v_local.x + ax.x * v_local.y) / det
    );
    float cov;
    if (v_shape.x > 0.0) {
      vec2 len = vec2(length(ax), length(ay));
      vec2 q = uvp * len;
      float d = sd_rounded_box(q, len, min(v_shape.x, min(len.x, len.y)));
      if (d >= 0.5) {
        discard;
      }
      cov = clamp(0.5 - d, 0.0, 1.0);
    } else {
      vec2 fw = vec2(fwidth(uvp.x), fwidth(uvp.y));
      cov = clamp(0.5 + (1.0 - abs(uvp.x)) / max(fw.x, 1.0e-6), 0.0, 1.0)
          * clamp(0.5 + (1.0 - abs(uvp.y)) / max(fw.y, 1.0e-6), 0.0, 1.0);
      if (cov <= 0.0) {
        discard;
      }
    }
    if (v_extra.z > 0.0) {
      cov *= clip_coverage();
    }
    float t = clamp(0.5 + 0.5 * (uvp.x * v_extra.x + uvp.y * v_extra.y), 0.0, 1.0);
    vec4 grad = texture(u_tex, vec2(t, 0.5));
    out_color = grad * v_color * cov;
    return;
  }

  float d;
  if (v_type == 1u) {
    // 描边矩形：轮廓内外各扩展半个线宽
    if (all(lessThan(abs(v_local), v_shape.xy - (v_shape.z + v_shape.w + 0.5)))) discard;
    d = abs(sd_rounded_box(v_local, v_shape.xy, v_shape.z)) - v_shape.w;
  } else if (v_type == 4u) {
    d = length(v_local) - v_shape.x;
    if (v_shape.w > 0.0) {
      d = abs(d) - v_shape.w;
    }
  } else if (v_type == 5u) {
    // 圆头线段：先求线段上最近点的参数
    float t = clamp(dot(v_local, v_shape.xy) * v_shape.z, 0.0, 1.0);
    d = length(v_local - v_shape.xy * t) - v_shape.w;
  } else {
    vec2 p = vec2(dot(v_local, v_axes.xy), dot(v_local, v_axes.zw));
    if (v_type == 6u) {
      d = sd_rounded_box(p, v_shape.xy, v_shape.z);
    } else {
      d = sd_ellipse(p, v_shape.xy);
    }
    if (v_shape.w > 0.0) {
      d = abs(d) - v_shape.w;
    }
  }
  if (d >= 0.5) {
    discard;
  }
  float cov = clamp(0.5 - d, 0.0, 1.0);
  if (v_extra.z > 0.0) {
    cov *= clip_coverage();
  }
  out_color = v_color * cov;
}
)glsl";

constexpr char kMeshVertGlsl[] = R"glsl(#version 310 es
precision highp float;
precision highp int;
precision highp sampler2D;

uniform vec4 scale_offset;

layout(location = 0) in vec2 in_pos;
layout(location = 1) in uint in_color;
layout(location = 2) in vec4 in_clip_rect;
layout(location = 3) in vec4 in_edge;
layout(location = 4) in float in_edge4;

out vec4 v_edge;
out float v_edge4;
flat out vec4 v_color;
flat out vec4 v_clip;

vec4 unpack_premul_argb(uint c) {
  float a = float((c >> 24u) & 0xFFu) * (1.0 / 255.0);
  float r = float((c >> 16u) & 0xFFu) * (1.0 / 255.0);
  float g = float((c >>  8u) & 0xFFu) * (1.0 / 255.0);
  float b = float( c         & 0xFFu) * (1.0 / 255.0);
  return vec4(r * a, g * a, b * a, a);
}

void main() {
  gl_Position = vec4(in_pos * scale_offset.xy + scale_offset.zw, 0.0, 1.0);
  v_edge = in_edge;
  v_edge4 = in_edge4;
  v_color = unpack_premul_argb(in_color);
  v_clip = in_clip_rect;
}
)glsl";

constexpr char kMeshFragGlsl[] = R"glsl(#version 310 es
precision highp float;
precision highp int;
precision highp sampler2D;

in vec4 v_edge;
flat in vec4 v_color;
flat in vec4 v_clip;
in float v_edge4;

layout(location = 0) out vec4 out_color;

uniform vec4 pixel_transform;

void main() {
  // 边距函数在屏幕空间是线性的，插值梯度就是轮廓边的单位法线
  float edge_k[5];
  edge_k[0] = v_edge.x;
  edge_k[1] = v_edge.y;
  edge_k[2] = v_edge.z;
  edge_k[3] = v_edge.w;
  edge_k[4] = v_edge4;
  float cover_k[5];
  vec2 normal[5];
  for (int k = 0; k < 5; ++k) {
    cover_k[k] = clamp(0.5 - edge_k[k], 0.0, 1.0);
    normal[k] = vec2(dFdx(edge_k[k]), dFdy(edge_k[k]));
  }

  // 还原当前图层对应的画布坐标，窗口和离屏纹理的纵轴方向不同
  vec2 pixel = gl_FragCoord.xy * pixel_transform.xy + pixel_transform.zw;
  if (pixel.x < v_clip.x || pixel.x > v_clip.z || pixel.y < v_clip.y || pixel.y > v_clip.w) {
    discard;
  }

  // 依次合并各条轮廓边的过渡带。未使用的槽位位于末尾，取值是很大的负数，对应的因子恒为 1
  float cov = cover_k[0];
  for (int k = 1; k < 5; ++k) {
    if (edge_k[k] < -1000.0) {
      continue;
    }
    // 两条边法线同向（曲线上的平滑拐角）时过渡带几乎重合，取较小值，否则相乘会让边缘发虚变细；
    // 法线反向（细描边的两侧）或接近垂直（尖角）时相乘，才能得到尖角与薄片的真实覆盖
    vec2 previous = normal[k - 1];
    float cosine = dot(previous, normal[k]) / max(length(previous) * length(normal[k]), 1.0e-6);
    float weights = 0.5 * (1.0 - clamp(cosine, -1.0, 1.0));
    cov = mix(min(cov, cover_k[k]), cov * cover_k[k], weights);
  }
  if (cov <= 0.0) {
    discard;
  }
  out_color = v_color * cov;
}
)glsl";

constexpr char kBlurVertGlsl[] = R"glsl(#version 310 es
precision highp float;
precision highp int;
precision highp sampler2D;

out vec2 v_uv;

void main() {
  vec2 pos = vec2(float((gl_VertexID == 1) ? 3 : -1), float((gl_VertexID == 2) ? 3 : -1));
  v_uv = pos * 0.5 + 0.5;
  gl_Position = vec4(pos, 0.0, 1.0);
}
)glsl";

constexpr char kBlurFragGlsl[] = R"glsl(#version 310 es
precision highp float;
precision highp int;
precision highp sampler2D;

uniform sampler2D u_tex;

uniform vec4 texel_step;
uniform vec4 params;

in vec2 v_uv;
layout(location = 0) out vec4 out_color;

void main() {
  vec2 step = texel_step.xy * texel_step.zw;
  float sigma = max(params.y, 0.5);
  float factor = -1.0 / (2.0 * sigma * sigma);
  vec4 sum = texture(u_tex, v_uv);
  float weight_sum = 1.0;
  for (int i = 1; i <= int(params.x); ++i) {
    float w = exp(factor * float(i * i));
    sum += (texture(u_tex, v_uv + step * float(i)) + texture(u_tex, v_uv - step * float(i))) * w;
    weight_sum += 2.0 * w;
  }
  out_color = sum / weight_sum;
}
)glsl";

} // namespace yuri::graphics::rhi::gles::shaders
