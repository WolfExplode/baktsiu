#pragma once
#include "common.h"
#include <GL/gl3w.h>
#include <string>
#include <map>
#include <vector>

namespace baktsiu {
class Shader {
  public:
    Shader() = default;
    Shader(const Shader &) = delete;
    Shader &operator=(const Shader &) = delete;
    ~Shader();
    void init(const std::string &name, const char *vertex, const char *fragment);
    void initCompute(const std::string &name, const char *source);
    void bind() const { glUseProgram(program); }
    void drawTriangle() const;
    void compute(GLuint x, GLuint y) const { glDispatchCompute(x, y, 1); }
    void setUniform(const char *key, bool v) { glUniform1i(location(key), v); }
    void setUniform(const char *key, int v) { glUniform1i(location(key), v); }
    void setUniform(const char *key, float v) { glUniform1f(location(key), v); }
    void setUniform(const char *key, Vec2i v) { glUniform2i(location(key), v.x, v.y); }
    void setUniform(const char *key, Vec2f v) { glUniform2f(location(key), v.x, v.y); }
    void setUniform(const char *key, Vec3f v) { glUniform3f(location(key), v.x, v.y, v.z); }
    void setUniform(const char *key, const std::vector<Vec4f> &v) {
        glUniform4fv(location(key), static_cast<GLsizei>(v.size()), &v.front().x);
    }

  private:
    GLint location(const char *key);
    GLuint program = 0, vao = 0;
    std::map<std::string, GLint, std::less<>> locations;
};
} // namespace baktsiu
