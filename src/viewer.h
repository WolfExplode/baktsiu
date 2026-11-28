#pragma once
#include "comparison.h"
#include "library.h"
#include "media_loader.h"
#include "video_source.h"
#include <unordered_map>

namespace baktsiu {
class Viewer {
  public:
    explicit Viewer(GLFWwindow *window);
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
    bool inspector = false, fit = true, sniper = false, splitting = false;
    bool playing = false, loop = false, help = false;
    int settle = 3;
    double time = 0;
    std::string message;
    Vec2f canvas{1}, cursor{};
    float top = 0, footer = 0, panel = 0;
    void remember();
    void sync();
    void refresh(int side);
    void tick(double dt);
    void menus();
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
