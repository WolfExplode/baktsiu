#pragma once
#include <GL/gl3w.h>
#include <atomic>
#include <memory>
#include <string>

struct GLFWwindow;
struct mpv_handle;
struct mpv_render_context;
namespace baktsiu {
class VideoSource {
  public:
    static bool accepts(const std::string &path);
    bool open(GLFWwindow *window, const std::string &path);
    ~VideoSource();
    // Poll pending metadata and upload a frame only when mpv has one ready.
    bool update(double target, bool play);
    double durationSec() const { return duration; }
    double frameDurationSec() const { return period; }
    int width() const { return w; }
    int height() const { return h; }
    GLuint texId() const { return texture; }
    std::string error;

  private:
    mpv_handle *player = nullptr;
    mpv_render_context *render = nullptr;
    GLuint framebuffer = 0, texture = 0;
    int w = 0, h = 0;
    double duration = 0, period = 1. / 30., previousTarget = -1;
    bool loaded = false, running = false, seeking = false;
    double lastSeek = -1;
    std::atomic_bool newFrame{false};
};
} // namespace baktsiu
