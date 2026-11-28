#include "shader.h"
#include <stdexcept>
#include <utility>

namespace baktsiu {
namespace {
GLuint link(const std::string &name, std::initializer_list<std::pair<GLenum, const char *>> stages) {
    const GLuint program = glCreateProgram();
    try {
        for (auto [type, source] : stages) {
            const GLuint shader = glCreateShader(type);
            glShaderSource(shader, 1, &source, nullptr);
            glCompileShader(shader);
            GLint compiled = 0;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
            if (!compiled) {
                char log[2048]{};
                glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
                glDeleteShader(shader);
                throw std::runtime_error(name + " shader compilation failed\n" + log);
            }
            glAttachShader(program, shader);
            glDeleteShader(shader);
        }
        glLinkProgram(program);
        GLint linked = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked) {
            char log[2048]{};
            glGetProgramInfoLog(program, sizeof(log), nullptr, log);
            throw std::runtime_error(name + " shader linking failed\n" + log);
        }
        return program;
    } catch (...) {
        glDeleteProgram(program);
        throw;
    }
}
} // namespace
Shader::~Shader() {
    if (program)
        glDeleteProgram(program);
    if (vao)
        glDeleteVertexArrays(1, &vao);
}
void Shader::init(const std::string &name, const char *vertex, const char *fragment) {
    program = link(name, {{GL_VERTEX_SHADER, vertex}, {GL_FRAGMENT_SHADER, fragment}});
    glGenVertexArrays(1, &vao);
}
void Shader::initCompute(const std::string &name, const char *source) {
    program = link(name, {{GL_COMPUTE_SHADER, source}});
}
GLint Shader::location(const char *key) {
    const auto found = locations.find(key);
    if (found != locations.end())
        return found->second;
    const auto id = glGetUniformLocation(program, key);
    locations.emplace(key, id);
    return id;
}
void Shader::drawTriangle() const {
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}
} // namespace baktsiu
