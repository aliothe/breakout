#include "engine/sdf_renderer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <string>

namespace breakout::engine {

namespace {

constexpr const char* kSdfVertexShader = R"(#version 300 es
precision highp float;

layout(location = 0) in vec2 a_quad_pos;   // [-0.5, 0.5]
layout(location = 1) in vec4 a_rect;       // center.xy, size.xy
layout(location = 2) in vec4 a_color;      // rgba
layout(location = 3) in vec4 a_params;     // corner_radius, glow, rotation_rad, kind

uniform mat4 u_projection;

out vec2 v_local_pos;
flat out vec2 v_half_size;
flat out vec4 v_color;
flat out vec3 v_sdf_params; // x: corner_radius, y: glow, z: kind

void main() {
  vec2 half_size = a_rect.zw * 0.5;
  // Pad quad bounds to spread * 4.5 so outer neon glow fades cleanly before quad edge.
  float spread = 4.0 + a_params.y * 8.0;
  float glow_pad = (a_params.y > 0.001) ? (spread * 4.5) : 2.0;
  vec2 padded_half = half_size + vec2(glow_pad);

  vec2 local_pos = a_quad_pos * 2.0 * padded_half;

  float c = cos(a_params.z);
  float s = sin(a_params.z);
  vec2 rotated = vec2(
    local_pos.x * c - local_pos.y * s,
    local_pos.x * s + local_pos.y * c
  );

  vec2 world_pos = a_rect.xy + rotated;
  gl_Position = u_projection * vec4(world_pos, 0.0, 1.0);

  v_local_pos = local_pos;
  v_half_size = half_size;
  v_color = a_color;
  v_sdf_params = vec3(a_params.x, a_params.y, a_params.w);
}
)";

constexpr const char* kSdfFragmentShader = R"(#version 300 es
precision highp float;

in vec2 v_local_pos;
flat in vec2 v_half_size;
flat in vec4 v_color;
flat in vec3 v_sdf_params; // x: corner_radius, y: glow, z: kind

out vec4 frag_color;

float sd_rounded_box(vec2 p, vec2 b, float r) {
  vec2 q = abs(p) - b + vec2(r);
  return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float sd_circle(vec2 p, float r) {
  return length(p) - r;
}

void main() {
  float corner_radius = v_sdf_params.x;
  float glow_strength = v_sdf_params.y;
  float shape_kind = v_sdf_params.z;

  float dist = (shape_kind > 0.5)
      ? sd_circle(v_local_pos, min(v_half_size.x, v_half_size.y))
      : sd_rounded_box(v_local_pos, v_half_size, corner_radius);

  float aa = max(fwidth(dist), 0.75);
  float fill_alpha = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, dist);

  // Subtle bright inner rim on neon shapes for crisp arcade readability.
  float rim = (1.0 - smoothstep(0.0, 2.5, abs(dist))) * fill_alpha * 0.25;

  float glow_alpha = 0.0;
  if (glow_strength > 0.001) {
    float spread = 4.0 + glow_strength * 8.0;
    float outer = exp(-max(dist, 0.0) / spread);
    glow_alpha = outer * min(glow_strength, 1.5) * 0.55;
  }

  float total_alpha = clamp(max(fill_alpha, glow_alpha), 0.0, 1.0) * v_color.a;
  if (total_alpha < 0.002) {
    discard;
  }

  vec3 base_rgb = v_color.rgb + vec3(rim);
  vec3 halo_rgb = v_color.rgb * (1.0 + glow_strength * 0.35);
  vec3 final_rgb = mix(halo_rgb, base_rgb, fill_alpha);

  frag_color = vec4(final_rgb, total_alpha);
}
)";

constexpr std::array<float, 12> kUnitQuadVertices = {
    -0.5f, -0.5f,
     0.5f, -0.5f,
     0.5f,  0.5f,
    -0.5f, -0.5f,
     0.5f,  0.5f,
    -0.5f,  0.5f,
};

}  // namespace

SdfRenderer::~SdfRenderer() {
  shutdown();
}

bool SdfRenderer::init(std::size_t initial_instance_capacity) {
  shutdown();

  std::string err;
  if (!shader_.build(kSdfVertexShader, kSdfFragmentShader, &err)) {
    std::fprintf(stderr, "SdfRenderer: shader build failed: %s\n", err.c_str());
    return false;
  }

  u_projection_loc_ = shader_.uniform_location("u_projection");
  if (u_projection_loc_ < 0) {
    std::fprintf(stderr, "SdfRenderer: uniform 'u_projection' not found\n");
    shutdown();
    return false;
  }

  glGenVertexArrays(1, &vao_);
  glGenBuffers(1, &quad_vbo_);
  glGenBuffers(1, &instance_vbo_);

  if (vao_ == 0 || quad_vbo_ == 0 || instance_vbo_ == 0) {
    std::fprintf(stderr, "SdfRenderer: failed to allocate GL buffers/VAO\n");
    shutdown();
    return false;
  }

  glBindVertexArray(vao_);

  // Per-vertex quad positions (location 0)
  glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(kUnitQuadVertices.size() * sizeof(float)),
               kUnitQuadVertices.data(),
               GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
  glVertexAttribDivisor(0, 0);

  // Per-instance attributes (locations 1, 2, 3)
  instance_capacity_ = std::max<std::size_t>(initial_instance_capacity, 64);
  glBindBuffer(GL_ARRAY_BUFFER, instance_vbo_);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(instance_capacity_ * sizeof(ShapeInstance)),
               nullptr,
               GL_DYNAMIC_DRAW);

  constexpr auto kStride = static_cast<GLsizei>(sizeof(ShapeInstance));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, kStride,
                        reinterpret_cast<const void*>(offsetof(ShapeInstance, x)));
  glVertexAttribDivisor(1, 1);

  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, kStride,
                        reinterpret_cast<const void*>(offsetof(ShapeInstance, r)));
  glVertexAttribDivisor(2, 1);

  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, kStride,
                        reinterpret_cast<const void*>(offsetof(ShapeInstance, corner_radius)));
  glVertexAttribDivisor(3, 1);

  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  return true;
}

void SdfRenderer::shutdown() noexcept {
  if (instance_vbo_ != 0) {
    glDeleteBuffers(1, &instance_vbo_);
    instance_vbo_ = 0;
  }
  if (quad_vbo_ != 0) {
    glDeleteBuffers(1, &quad_vbo_);
    quad_vbo_ = 0;
  }
  if (vao_ != 0) {
    glDeleteVertexArrays(1, &vao_);
    vao_ = 0;
  }
  shader_.reset(true);
  u_projection_loc_ = -1;
  instance_capacity_ = 0;
}

void SdfRenderer::on_context_lost() noexcept {
  shader_.reset(false);
  vao_ = 0;
  quad_vbo_ = 0;
  instance_vbo_ = 0;
  u_projection_loc_ = -1;
  // Preserve instance_capacity_ so on_context_restored() restores grown buffer capacity.
}

bool SdfRenderer::on_context_restored() {
  const std::size_t restore_capacity = std::max<std::size_t>(instance_capacity_, 1024);
  return init(restore_capacity);
}

void SdfRenderer::begin_frame(Color letterbox_clear,
                              Color playfield_clear,
                              int framebuffer_width,
                              int framebuffer_height,
                              const LetterboxViewport& viewport) const noexcept {
  // Clear entire framebuffer for letterbox bars.
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, framebuffer_width, framebuffer_height);
  glClearColor(letterbox_clear.r, letterbox_clear.g, letterbox_clear.b, letterbox_clear.a);
  glClear(GL_COLOR_BUFFER_BIT);

  // Scissor and clear only the active 800x600 letterboxed playfield.
  glEnable(GL_SCISSOR_TEST);
  glScissor(viewport.x, viewport.y, viewport.width, viewport.height);
  glViewport(viewport.x, viewport.y, viewport.width, viewport.height);
  glClearColor(playfield_clear.r, playfield_clear.g, playfield_clear.b, playfield_clear.a);
  glClear(GL_COLOR_BUFFER_BIT);
}

bool SdfRenderer::ensure_instance_capacity(std::size_t required_count) {
  if (required_count <= instance_capacity_) {
    return false;
  }
  std::size_t new_capacity = std::max<std::size_t>(instance_capacity_, 64);
  while (new_capacity < required_count) {
    new_capacity *= 2;
  }
  instance_capacity_ = new_capacity;
  glBindBuffer(GL_ARRAY_BUFFER, instance_vbo_);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(instance_capacity_ * sizeof(ShapeInstance)),
               nullptr,
               GL_DYNAMIC_DRAW);
  return true;
}

void SdfRenderer::render(const ShapeBatch& batch, const Mat4& projection) {
  if (!is_ready() || batch.empty()) {
    return;
  }

  const bool grew = ensure_instance_capacity(batch.count());

  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  shader_.use();
  glUniformMatrix4fv(u_projection_loc_, 1, GL_FALSE, projection.data());

  glBindVertexArray(vao_);
  glBindBuffer(GL_ARRAY_BUFFER, instance_vbo_);
  if (!grew) {
    // Orphan previous instance buffer storage before streaming this frame's batch.
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(instance_capacity_ * sizeof(ShapeInstance)),
                 nullptr,
                 GL_DYNAMIC_DRAW);
  }
  glBufferSubData(GL_ARRAY_BUFFER,
                  0,
                  static_cast<GLsizeiptr>(batch.byte_size()),
                  batch.data());

  glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(batch.count()));

  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

}  // namespace breakout::engine
