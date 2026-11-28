#pragma once
#include "comparison.h"
#include "library.h"
#include "media_loader.h"
#include "video_source.h"
#include <optional>
#include <unordered_map>

namespace baktsiu {
struct WindowDrag {
    Vec2i cursorAtPress{}, windowAtPress{};
    bool pastThreshold = false;

    Vec2i position(Vec2i screenCursor, float threshold) {
        const auto delta = screenCursor - cursorAtPress;
        if (glm::length(Vec2f(delta)) >= threshold)
            pastThreshold = true;
        return pastThreshold ? windowAtPress + delta : windowAtPress;
    }
};

class Viewer {
  public:
    explicit Viewer(GLFWwindow *window);
    ~Viewer();
    void open(const std::vector<std::string> &files);
    void run(Layout initial);
    void frame(double dt);

  private:
    struct Slot {
        std::string path, error;
        uintmax_t bytes = 0;
        TextureSPtr image;
        std::unique_ptr<VideoSource> video;
        double start = 0;
        bool animated = false;
    };
    GLFWwindow *window;
    Library library;
    std::deque<Library> history;
    std::unordered_map<std::string, Vec2i> inputProfiles;
    std::array<Slot, 2> slots;
    std::array<Frame, 2> frames;
    std::array<uint64_t, 2> generations{};
    Comparison renderer;
    MediaLoader loader;
    Display display;
    Camera camera, beforeSniper;
    Vec2f zoomAnchor{}, zoomCenter{}, panResidual{};
    bool zoomAnchorLocked = false;
    std::optional<WindowDrag> windowDrag;
    bool inspector = false, fit = true, sniper = false, splitting = false;
    bool playing = false, loop = false, help = false;
    int settle = 3;
    double time = 0;
    std::string message;
    Vec2f canvas{1}, cursor{};
    float top = 32, footer = 0, panel = 0;
    Shader thumbnailShader;
    RenderTexture thumbnailTarget;
    std::unordered_map<std::string, GLuint> thumbnails;
    bool thumbnailPending = false;
    GLuint thumbnail(const std::string &path);
    void storeThumbnail(const std::string &path, GLuint texture);
    void remember();
    void sync();
    void refresh(int side);
    void tick(double dt);
    void toolbar();
    bool peek = false, confirmRemove = false, confirmClear = false;
    float toolbarWidth = 570, propSplit = .65f;
    void properties();
    void transport();
    void input();
    void dialog(bool save);
    void swap();
    void setLayout(Layout value);
    void fitView();
    void overlays();
    void updateFonts();
    bool fontsDirty = true, sized = false, scrubbing = false, resumeAfterScrub = false;
    std::vector<unsigned short> glyphRanges;
    void remove();
    void clear();
    std::array<double, 2> bounds() const;
};
} // namespace baktsiu
