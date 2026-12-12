#pragma once

#include <GLES3/gl3.h>
#include <string>
#include <string_view>

namespace breakout::engine {

class ShaderProgram {
 public:
  ShaderProgram() = default;
  ~ShaderProgram();

  ShaderProgram(const ShaderProgram&) = delete;
  ShaderProgram& operator=(const ShaderProgram&) = delete;

  ShaderProgram(ShaderProgram&& other) noexcept;
  ShaderProgram& operator=(ShaderProgram&& other) noexcept;

  [[nodiscard]] bool build(std::string_view vertex_source,
                           std::string_view fragment_source,
                           std::string* error_log = nullptr);

  void reset(bool delete_gl_object = true) noexcept;
  void use() const noexcept;

  [[nodiscard]] GLuint id() const noexcept { return program_; }
  [[nodiscard]] bool valid() const noexcept { return program_ != 0; }
  [[nodiscard]] GLint uniform_location(const char* name) const noexcept;

 private:
  GLuint program_ = 0;
};

}  // namespace breakout::engine
