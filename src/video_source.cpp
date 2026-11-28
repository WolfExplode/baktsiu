#include "video_source.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string_view>
#ifdef USE_VIDEO
#include <mpv/client.h>
#include <mpv/render_gl.h>
#include <windows.h>
#endif

namespace baktsiu {
bool VideoSource::accepts(const std::string &path) {
    auto ext = std::filesystem::u8path(path).extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    constexpr std::string_view types[] = {".mp4",  ".m4v", ".mov", ".webm", ".mkv",  ".avi",
                                          ".wmv",  ".flv", ".mpg", ".mpeg", ".ogv",  ".ts",
                                          ".m2ts", ".3gp", ".asf", ".divx", ".xvid", ".y4m"};
    return std::find(std::begin(types), std::end(types), ext) != std::end(types);
}
#ifdef USE_VIDEO
bool VideoSource::open(GLFWwindow *, const std::string &path) {
    static const HMODULE module = LoadLibraryExW(
        L"libmpv-2.dll", nullptr, LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) {
        error = "Video decoder DLL unavailable";
        return false;
    }
    player = mpv_create();
    if (!player)
        return false;
    mpv_set_option_string(player, "config", "no");
    mpv_set_option_string(player, "audio", "no");
    mpv_set_option_string(player, "vo", "libmpv");
    mpv_set_option_string(player, "hwdec", "auto-safe");
    mpv_set_option_string(player, "pause", "yes");
    mpv_set_option_string(player, "keep-open", "always");
    mpv_set_option_string(player, "osd-level", "0");
    if (mpv_initialize(player) < 0)
        return false;
    mpv_opengl_init_params gl{};
    gl.get_proc_address = [](void *, const char *name) {
        return reinterpret_cast<void *>(glfwGetProcAddress(name));
    };
    mpv_render_param params[] = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
                                 {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
                                 {}};
    if (mpv_render_context_create(&render, player, params) < 0)
        return false;
    mpv_set_wakeup_callback(player, [](void *) { glfwPostEmptyEvent(); }, nullptr);
    mpv_render_context_set_update_callback(
        render,
        [](void *p) {
            auto &self = *static_cast<VideoSource *>(p);
            if (!self.newFrame.exchange(true))
                glfwPostEmptyEvent();
        },
        this);
    const char *cmd[] = {"loadfile", path.c_str(), nullptr};
    return mpv_command_async(player, 0, cmd) >= 0;
}
VideoSource::~VideoSource() {
    if (player)
        mpv_set_wakeup_callback(player, nullptr, nullptr);
    if (render) {
        mpv_render_context_set_update_callback(render, nullptr, nullptr);
        mpv_render_context_free(render);
    }
    if (player)
        mpv_terminate_destroy(player);
    if (texture)
        glDeleteTextures(1, &texture);
    if (framebuffer)
        glDeleteFramebuffers(1, &framebuffer);
}
bool VideoSource::update(double target, bool play) {
    if (!render || !error.empty())
        return false;
    for (;;) {
        auto *event = mpv_wait_event(player, 0);
        if (event->event_id == MPV_EVENT_NONE)
            break;
        if (event->event_id == MPV_EVENT_END_FILE) {
            auto *end = static_cast<mpv_event_end_file *>(event->data);
            if (end->reason == MPV_END_FILE_REASON_ERROR) {
                error = mpv_error_string(end->error);
                return false;
            }
        }
        if (event->event_id == MPV_EVENT_PLAYBACK_RESTART)
            seeking = false;
        if (event->event_id == MPV_EVENT_FILE_LOADED || event->event_id == MPV_EVENT_VIDEO_RECONFIG) {
            int64_t dw = 0, dh = 0;
            mpv_get_property(player, "dwidth", MPV_FORMAT_INT64, &dw);
            mpv_get_property(player, "dheight", MPV_FORMAT_INT64, &dh);
            mpv_get_property(player, "duration", MPV_FORMAT_DOUBLE, &duration);
            double fps = 0;
            if (mpv_get_property(player, "container-fps", MPV_FORMAT_DOUBLE, &fps) >= 0 && fps > 0)
                period = 1 / fps;
            if (dw > 0 && dh > 0 && (dw != w || dh != h)) {
                w = int(dw);
                h = int(dh);
                if (!texture)
                    glGenTextures(1, &texture);
                if (!framebuffer)
                    glGenFramebuffers(1, &framebuffer);
                glBindTexture(GL_TEXTURE_2D, texture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                loaded = true;
                newFrame = true;
            }
        }
    }
    if (!loaded)
        return false;
    const bool advance = play && target >= 0 && target < duration;
    target = std::clamp(target, 0., std::max(0., duration - period * .5));
    if (advance != running) {
        int pause = !advance;
        mpv_set_property(player, "pause", MPV_FORMAT_FLAG, &pause);
        running = advance;
    }
    double position = 0;
    const double now = glfwGetTime();
    const bool jumped = previousTarget >= 0 && (target < previousTarget || target - previousTarget > .25);
    const bool drift = advance && !seeking && now - lastSeek > .5 &&
                       mpv_get_property(player, "time-pos", MPV_FORMAT_DOUBLE, &position) >= 0 &&
                       std::abs(position - target) > std::max(.12, period * 2);
    if ((!advance && target != previousTarget) || jumped || drift) {
        const auto timestamp = std::to_string(target);
        const char *cmd[] = {"seek", timestamp.c_str(), "absolute+exact", nullptr};
        if (mpv_command_async(player, 0, cmd) >= 0) {
            seeking = true;
            lastSeek = now;
        }
    }
    previousTarget = target;
    if (!newFrame.exchange(false))
        return false;
    mpv_render_context_update(render);
    mpv_opengl_fbo fbo{int(framebuffer), w, h, GL_RGBA8};
    int block = 0;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &fbo}, {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block}, {}};
    mpv_render_context_render(render, params);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}
#else
bool VideoSource::open(GLFWwindow *, const std::string &) {
    error = "Video decoder unavailable in this build";
    return false;
}
VideoSource::~VideoSource() = default;
bool VideoSource::update(double, bool) { return false; }
#endif
} // namespace baktsiu
