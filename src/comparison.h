#pragma once
#include "shader.h"
#include "texture.h"
#include <array>

namespace baktsiu {
enum class Layout { Single, Split, Columns };
struct Camera {
    float scale = 1;
    std::array<Vec2f, 2> pan{Vec2f(0), Vec2f(0)}; // screen pixels, y increases downward
    void zoom(float factor, Vec2f cursor, Vec2f center);
};
struct Display {
    Layout layout = Layout::Single;
    float split = .5f, exposure = 0, gamma = 2.2f;
    int channel = 0, output = 0, difference = 1;
    bool markers = false, shadows = true, highlights = true, tone = false;
    bool smooth = false, tile = false, names = true;
};
struct Frame {
    GLuint texture = 0;
    Vec2i pixels{1};
    Vec2f displaySize{1};
    int encoding = 5, primaries = 0;
    bool flipX = false, flipY = false, dirty = true;
};
class Comparison {
  public:
    Comparison();
    ~Comparison();
    void draw(std::array<Frame, 2> &frames, const Display &settings, const Camera &camera, Vec2i origin,
              Vec2i canvas, Vec2f cursor, bool inspect);
    std::array<std::array<int, 768>, 2> histograms{};
    struct Pixel {
        Vec2i position{-1};
        Vec4f rgba{0};
        bool valid = false;
    };
    std::array<Pixel, 2> samples;
    bool supportsHistogram() const { return hasCompute; }

  private:
    Shader grade, present, histogram;
    RenderTexture graded[2];
    Sampler nearest;
    GLuint digits = 0, bins = 0;
    bool hasCompute = false;
    std::array<bool, 2> statsReady{};
    void updateHistogram(int side, Vec2i size);
};
} // namespace baktsiu
