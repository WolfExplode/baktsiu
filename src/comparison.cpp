#include "comparison.h"
#include "shaders.h"
#include <windows.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include <algorithm>
#include <stb_truetype.h>

namespace baktsiu {
void Camera::zoom(float factor, Vec2f cursor, Vec2f center) {
    const float next = std::clamp(scale * factor, .125f, 256.f);
    const auto ratio = next / scale;
    const Vec2f pivot = cursor - center;
    for (auto &p : pan)
        p = pivot + (p - pivot) * ratio;
    scale = next;
}

Comparison::Comparison() {
    grade.init("Linear ACES", quad_vert, color_grading_frag);
    present.init("Compare", quad_vert, present_frag);
    nearest.initialize(GL_NEAREST, GL_NEAREST);
    hasCompute = gl3wIsSupported(4, 3);
    if (hasCompute) {
        histogram.initCompute("Histogram", statistics_comp);
        glGenTextures(1, &bins);
        glBindTexture(GL_TEXTURE_2D, bins);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_R32I, 768, 1);
    }
    const auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(101), MAKEINTRESOURCEW(10));
    const auto bytes = static_cast<const unsigned char *>(LockResource(LoadResource(nullptr, resource)));
    unsigned char atlas[256 * 256]{};
    stbtt_bakedchar chars[12]{};
    stbtt_BakeFontBitmap(bytes, 0, 84, atlas, 256, 256, '.', 12, chars);
    std::vector<Vec4f> ranges, transforms;
    for (char c : std::string("0123456789.")) {
        const auto &g = chars[c - '.'];
        ranges.emplace_back(Vec4f(g.x0, g.y0, g.x1, g.y1) / 256.f);
        transforms.emplace_back((g.x1 - g.x0) / g.xadvance, (g.y1 - g.y0) / 84.f, g.xoff / g.xadvance,
                                (84 + g.yoff) / 84);
    }
    glGenTextures(1, &digits);
    glBindTexture(GL_TEXTURE_2D, digits);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 256, 256, 0, GL_RED, GL_UNSIGNED_BYTE, atlas);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    present.bind();
    present.setUniform("uCharUvRanges", ranges);
    present.setUniform("uCharUvXforms", transforms);
    present.setUniform("uFontImage", 2);
    present.setUniform("uImage1", 0);
    present.setUniform("uImage2", 1);
    present.setUniform("uPixelBorderHighlightColor", Vec3f(.153f, .980f, .718f));
}
Comparison::~Comparison() {
    for (auto &texture : graded)
        texture.release();
    glDeleteTextures(1, &digits);
    glDeleteTextures(1, &bins);
    nearest.release();
}

void Comparison::updateHistogram(int side, Vec2i size) {
    auto &result = histograms[side];
    result.fill(0);
    glBindTexture(GL_TEXTURE_2D, bins);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 768, 1, GL_RED_INTEGER, GL_INT, result.data());
    histogram.bind();
    glBindImageTexture(0, graded[side].id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    glBindImageTexture(1, bins, 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32I);
    histogram.setUniform("uImageSize", size);
    histogram.setUniform("uValueScale", 255.f);
    histogram.compute((size.x + 15) / 16, (size.y + 15) / 16);
    glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RED_INTEGER, GL_INT, result.data());
    statsReady[side] = true;
}

void Comparison::draw(std::array<Frame, 2> &frames, const Display &d, const Camera &camera, Vec2i origin,
                      Vec2i canvas, Vec2f cursor, bool inspect) {
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    const bool pair = d.layout != Layout::Single && frames[1].texture;
    const bool columns = pair && d.layout == Layout::Columns;
    const Vec2f size(canvas);
    const Vec2f ref = pair ? glm::max(frames[0].displaySize, frames[1].displaySize) : frames[0].displaySize;
    const int hoverSide = columns && cursor.x >= size.x * d.split ? 1 : 0;
    Vec2f center = size * .5f;
    if (columns)
        center.x = size.x * .5f * (hoverSide ? 1 + d.split : d.split);
    const Vec2f refPoint = (cursor - center - camera.pan[hoverSide]) / camera.scale + ref * .5f;
    for (int side : {0, 1})
        if (!frames[side].texture && graded[side].id()) {
            graded[side].release();
            samples[side].position = Vec2i(-1);
            histograms[side].fill(0);
            statsReady[side] = false;
        }
    for (int s = 0; s < (pair ? 2 : 1); ++s) {
        auto &f = frames[s];
        if (!f.texture)
            continue;
        glActiveTexture(GL_TEXTURE0);
        const bool changed = f.dirty;
        if (changed) {
            graded[s].bindAsOutput(f.pixels, GL_RGBA16F);
            glViewport(0, 0, f.pixels.x, f.pixels.y);
            grade.bind();
            grade.setUniform("uImage", 0);
            grade.setUniform("uEV", d.exposure);
            grade.setUniform("uInImageProp", Vec2i(f.encoding, f.primaries));
            glBindTexture(GL_TEXTURE_2D, f.texture);
            nearest.bind(0);
            grade.drawTriangle();
            nearest.unbind(0);
            graded[s].unbind();
            f.dirty = false;
            statsReady[s] = false;
        }
        {
            auto &sample = samples[s];
            const Vec2f extent = f.displaySize * std::min(ref.x / f.displaySize.x, ref.y / f.displaySize.y);
            auto uv = (refPoint - (ref - extent) * .5f) / extent;
            if (d.tile && !columns)
                uv = glm::fract(uv);
            if (cursor.x < 0 || cursor.y < 0 || cursor.x >= size.x || cursor.y >= size.y || uv.x < 0 ||
                uv.y < 0 || uv.x >= 1 || uv.y >= 1)
                sample.position = Vec2i(-1);
            else {
                auto px = Vec2i(uv * Vec2f(f.pixels));
                if (f.flipX)
                    px.x = f.pixels.x - 1 - px.x;
                if (f.flipY)
                    px.y = f.pixels.y - 1 - px.y;
                if (changed || px != sample.position || !sample.valid) {
                    sample.position = px;
                    sample.valid = inspect;
                    if (inspect) {
                        graded[s].bindAsOutput(f.pixels, GL_RGBA16F);
                        glReadPixels(px.x, f.pixels.y - 1 - px.y, 1, 1, GL_RGBA, GL_FLOAT, &sample.rgba.x);
                        graded[s].unbind();
                    }
                }
            }
        }
        if (!inspect) samples[s].valid = false;
        if (inspect && hasCompute && !statsReady[s])
            updateHistogram(s, f.pixels);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(origin.x, origin.y, canvas.x, canvas.y);
    glClearColor(.45f, .55f, .60f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!frames[0].texture || canvas.x <= 0 || canvas.y <= 0)
        return;
    present.bind();
    auto set = [&](const char *name, auto value) { present.setUniform(name, value); };
    for (int s : {0, 1}) {
        glActiveTexture(GL_TEXTURE0 + s);
        graded[pair ? s : 0].bindAsInput(d.smooth && camera.scale <= 5);
        const float width = columns ? size.x * (s ? 1 - d.split : d.split) : size.x;
        const Vec2f offset =
            (Vec2f(width, size.y) - ref * camera.scale) * .5f + Vec2f(camera.pan[s].x, -camera.pan[s].y);
        set(s ? "uOffsetExtra" : "uOffset", offset);
        set(s ? "uTex2Size" : "uTex1Size", frames[s].displaySize);
        set(s ? "uFlipImage2" : "uFlipImage1", frames[s].flipY);
        set(s ? "uFlipImage2H" : "uFlipImage1H", frames[s].flipX);
    }
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, digits);
    set("uRelativeOffset", (camera.pan[1] - camera.pan[0]) * Vec2f(1, -1));
    set("uImageSize", ref * camera.scale);
    set("uRefImageSize", ref);
    set("uWindowSize", size);
    set("uImageScale", camera.scale);
    set("uSplitPos", pair ? d.split : 1.f);
    set("uSideBySide", int(columns));
    set("uCursorPos", Vec2f(cursor.x, size.y - cursor.y));
    set("uEnablePixelHighlight", true);
    set("uPresentMode", d.channel);
    set("uDisplayGamma", d.gamma);
    set("uOutTransformType", d.output);
    set("uApplyToneMapping", d.tone && !d.channel);
    set("uPixelMarkerFlags",
        d.markers ? (pair ? d.difference : (d.highlights ? 4 : 0) | (d.shadows ? 8 : 0)) : 0);
    set("uWrapAround", d.tile);
    present.drawTriangle();
    glActiveTexture(GL_TEXTURE0);
}
} // namespace baktsiu
