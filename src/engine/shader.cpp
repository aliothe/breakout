#include "engine/shader.hpp"

#include <utility>
#include <vector>

namespace breakout::engine {

namespace {

GLuint compile_shader(GLenum type, std::string_view source, std::string* error_log) {
  const GLuint shader = glCreateShader(type);
  if (shader == 0) {
    if (error_log != nullptr) {
      *error_log = "glCreateShader returned 0";
    }
    return 0;
  }

  const char* data = source.data();
  const auto length = static_cast<GLint>(source.size());
  glShaderSource(shader, 1, &data, &length);
  glCompileShader(shader);

  GLint compiled = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (compiled == GL_TRUE) {
    return shader;
  }

  if (error_log != nullptr) {
    GLint log_length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_length);
    if (log_length > 1) {
      std::string log(static_cast<std::size_t>(log_length), '\0');
      GLsizei written = 0;
      glGetShaderInfoLog(shader, log_length, &written, log.data());
      log.resize(static_cast<std::size_t>(written));
      *error_log = std::move(log);
    } else {
      *error_log = "Shader compilation failed with empty log";
    }
  }

  glDeleteShader(shader);
  return 0;
}

}  // namespace

ShaderProgram::~ShaderProgram() {
  reset(true);
}

ShaderProgram::ShaderProgram(ShaderProgram&& other) noexcept
    : program_(std::exchange(other.program_, 0)) {}

ShaderProgram& ShaderProgram::operator=(ShaderProgram&& other) noexcept {
  if (this != &other) {
    reset(true);
    program_ = std::exchange(other.program_, 0);
  }
  return *this;
}

bool ShaderProgram::build(std::string_view vertex_source,
                          std::string_view fragment_source,
                          std::string* error_log) {
  reset(true);

  std::string local_err;
  const GLuint vs = compile_shader(GL_VERTEX_SHADER, vertex_source, &local_err);
  if (vs == 0) {
    if (error_log != nullptr) {
      *error_log = "Vertex shader error: " + local_err;
    }
    return false;
  }

  const GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fragment_source, &local_err);
  if (fs == 0) {
    glDeleteShader(vs);
    if (error_log != nullptr) {
      *error_log = "Fragment shader error: " + local_err;
    }
    return false;
  }

  const GLuint program = glCreateProgram();
  if (program == 0) {
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (error_log != nullptr) {
      *error_log = "glCreateProgram returned 0";
    }
    return false;
  }

  glAttachShader(program, vs);
  glAttachShader(program, fs);
  glLinkProgram(program);

  glDetachShader(program, vs);
  glDetachShader(program, fs);
  glDeleteShader(vs);
  glDeleteShader(fs);

  GLint linked = GL_FALSE;
  glGetProgramiv(program, GL_LINK_STATUS, &linked);
  if (linked != GL_TRUE) {
    if (error_log != nullptr) {
      GLint log_length = 0;
      glGetProgramiv(program, GL_INFO_LOG_LENGTH, &log_length);
      if (log_length > 1) {
        std::string log(static_cast<std::size_t>(log_length), '\0');
        GLsizei written = 0;
        glGetProgramInfoLog(program, log_length, &written, log.data());
        log.resize(static_cast<std::size_t>(written));
        *error_log = "Program link error: " + log;
      } else {
        *error_log = "Program link failed with empty log";
      }
    }
    glDeleteProgram(program);
    return false;
  }

  program_ = program;
  return true;
}

void ShaderProgram::reset(bool delete_gl_object) noexcept {
  if (program_ != 0 && delete_gl_object) {
    glDeleteProgram(program_);
  }
  program_ = 0;
}

void ShaderProgram::use() const noexcept {
  glUseProgram(program_);
}

GLint ShaderProgram::uniform_location(const char* name) const noexcept {
  if (program_ == 0) {
    return -1;
  }
  return glGetUniformLocation(program_, name);
}

}  // namespace breakout::engine
