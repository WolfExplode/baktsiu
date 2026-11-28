#include "viewer.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_internal.h"
#include "shaders.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <portable_file_dialogs.h>
#include <windows.h>

namespace fs = std::filesystem;
namespace baktsiu {
namespace {
constexpr int fixed =
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
std::string timestamp(double t) {
    int seconds = int(std::max(0., t));
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    return buffer;
}
std::string filename(const std::string &path) { return fs::u8path(path).filename().u8string(); }
bool sessionPath(const fs::path &path) { return _wcsicmp(path.extension().c_str(), L".bts") == 0; }
void region(const char *name, float x, float y, float w, float h) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({w, h});
    ImGui::Begin(name, nullptr, fixed);
}
} // namespace
Viewer::Viewer(GLFWwindow *w) : window(w) {
    glfwSetWindowUserPointer(w, this);
    glfwSetDropCallback(w, [](GLFWwindow *w, int n, const char **paths) {
        static_cast<Viewer *>(glfwGetWindowUserPointer(w))->open({paths, paths + n});
    });
}
Viewer::~Viewer() {
    for (auto &[path, texture] : thumbnails)
        glDeleteTextures(1, &texture);
    thumbnailTarget.release();
}
GLuint Viewer::thumbnail(const std::string &path) {
    if (auto it = thumbnails.find(path); it != thumbnails.end())
        return it->second;
    if (!thumbnailPending && !VideoSource::accepts(path)) {
        thumbnailPending = true;
        loader.request({2, 0, path});
    }
    return 0;
}
void Viewer::storeThumbnail(const std::string &path, GLuint texture) {
    if (thumbnails.size() >= 256 && !thumbnails.contains(path)) {
        auto entry = thumbnails.begin();
        glDeleteTextures(1, &entry->second);
        thumbnails.erase(entry);
    }
    GLuint &preview = thumbnails[path];
    if (!texture)
        return;
    if (!thumbnailTarget.id())
        thumbnailShader.init("Thumbnail", quad_vert,
                             "#version 330\nin vec2 vUV; out vec4 color; uniform sampler2D source; void "
                             "main(){color=texture(source,vUV);}");
    glActiveTexture(GL_TEXTURE0);
    thumbnailTarget.bindAsOutput({28, 22}, GL_RGBA8);
    glViewport(0, 0, 28, 22);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D, texture);
    thumbnailShader.bind();
    thumbnailShader.setUniform("source", 0);
    thumbnailShader.drawTriangle();
    if (!preview)
        glGenTextures(1, &preview);
    glBindTexture(GL_TEXTURE_2D, preview);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 0, 0, 28, 22, 0);
    thumbnailTarget.unbind();
}
void Viewer::updateFonts() {
    if (!fontsDirty)
        return;
    fontsDirty = false;
    ImFontGlyphRangesBuilder builder;
    for (const auto &path : library.paths)
        builder.AddText(filename(path).c_str());
    ImVector<ImWchar> ranges;
    builder.BuildRanges(&ranges);
    std::vector<ImWchar> extended;
    for (int i = 0; ranges[i]; i += 2) {
        if (ranges[i + 1] <= 255)
            continue;
        extended.push_back(std::max<ImWchar>(256, ranges[i]));
        extended.push_back(ranges[i + 1]);
    }
    extended.push_back(0);
    if (extended == glyphRanges)
        return;
    auto &atlas = *ImGui::GetIO().Fonts;
    ImGui_ImplOpenGL3_DestroyFontsTexture();
    atlas.Clear();
    glyphRanges = std::move(extended);
    auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(102), MAKEINTRESOURCEW(10));
    ImFontConfig body;
    body.FontDataOwnedByAtlas = false;
    atlas.AddFontFromMemoryTTF(LockResource(LoadResource(nullptr, resource)),
                               SizeofResource(nullptr, resource), 15, &body);
    static const ImWchar icons[] = {0xf000, 0xf8d9, 0};
    auto iconResource = FindResourceW(nullptr, MAKEINTRESOURCEW(103), MAKEINTRESOURCEW(10));
    ImFontConfig icon = body;
    icon.MergeMode = true;
    icon.PixelSnapH = true;
    icon.GlyphMinAdvanceX = 16;
    atlas.AddFontFromMemoryTTF(LockResource(LoadResource(nullptr, iconResource)),
                               SizeofResource(nullptr, iconResource), 16, &icon, icons);
    if (glyphRanges.front()) {
        wchar_t windows[MAX_PATH]{};
        GetWindowsDirectoryW(windows, MAX_PATH);
        for (const auto *file : {"segoeui.ttf", "msyh.ttc", "malgun.ttf", "meiryo.ttc"}) {
            auto font = fs::path(windows) / "Fonts" / file;
            if (!fs::exists(font))
                continue;
            ImFontConfig fallback;
            fallback.MergeMode = true;
            atlas.AddFontFromFileTTF(font.string().c_str(), 16, &fallback, glyphRanges.data());
        }
    }
    ImGui_ImplOpenGL3_CreateFontsTexture();
    atlas.ClearInputData();
}
void Viewer::remember() {
    history.push_back(library);
    if (history.size() > 16)
        history.pop_front();
}
void Viewer::open(const std::vector<std::string> &files) {
    std::vector<std::string> added;
    for (const auto &raw : files) {
        try {
            auto path = fs::absolute(fs::u8path(raw)).lexically_normal();
            if (sessionPath(path)) {
                auto paths = readSession(path);
                added.insert(added.end(), paths.begin(), paths.end());
            } else
                added.push_back(path.generic_u8string());
        } catch (const std::exception &e) {
            message = e.what();
        }
    }
    if (added.empty())
        return;
    remember();
    const auto count = library.paths.size();
    library.append(added);
    fontsDirty = true;
    if (!VideoSource::accepts(added.back())) {
        library.select(0, int(library.paths.size()) - 1);
        if (count < 2 && library.paths.size() >= 2)
            library.selected[1] = 0;
        camera = {};
        fit = false;
    } else if (count >= 2) {
        library.select(display.layout == Layout::Single ? 0 : 1, int(count));
    }
    if (count < 2 && library.paths.size() >= 2)
        setLayout(Layout::Split);
    settle = 3;
}
void Viewer::refresh(int side) {
    auto &s = slots[side];
    const auto generation = ++generations[side];
    const int index = library.selected[side];
    s = {};
    frames[side] = {};
    if (index < 0 || (side && display.layout == Layout::Single))
        return;
    s.path = library.paths[index];
    std::error_code fileError;
    s.bytes = fs::file_size(fs::u8path(s.path), fileError);
    if (fileError)
        s.bytes = 0;
    if (auto it = inputProfiles.find(s.path); it != inputProfiles.end()) {
        frames[side].encoding = it->second.x;
        frames[side].primaries = it->second.y;
    }
    if (VideoSource::accepts(s.path)) {
        auto video = std::make_unique<VideoSource>();
        if (!video->open(window, s.path)) {
            s.error = video->error.empty() ? "Could not open video" : video->error;
            return;
        }
        s.video = std::move(video);
        playing = true;
        fit = true;
    } else
        loader.request({side, generation, s.path});
}
void Viewer::sync() {
    for (int side : {0, 1}) {
        const int i = library.selected[side];
        const std::string path =
            i >= 0 && (!side || display.layout != Layout::Single) ? library.paths[i] : "";
        if (slots[side].path != path)
            refresh(side);
    }
    for (auto &result : loader.take()) {
        const int side = result.request.side;
        if (side == 2) {
            thumbnailPending = false;
            storeThumbnail(result.request.path,
                           result.texture && result.texture->upload() ? result.texture->id() : 0);
            settle = 2;
            continue;
        }
        if (result.request.generation != generations[side])
            continue;
        auto &s = slots[side];
        if (!result.texture || !result.texture->upload()) {
            s.error = "Could not decode this file";
            continue;
        }
        s.image = std::move(result.texture);
        s.animated = result.animated;
        auto &f = frames[side];
        f.texture = s.image->id();
        storeThumbnail(s.path, f.texture);
        f.pixels = s.image->size();
        f.displaySize = s.image->size();
        if (!inputProfiles.contains(s.path))
            f.encoding = result.linear ? 0 : 5;
        f.dirty = true;
        settle = 2;
    }
}
void Viewer::swap() {
    if (library.selected[1] < 0)
        return;
    std::swap(library.selected[0], library.selected[1]);
    if (display.layout != Layout::Single && frames[0].texture && frames[1].texture) {
        std::swap(slots[0], slots[1]);
        std::swap(frames[0], frames[1]);
        frames[0].dirty = frames[1].dirty = true;
    }
}
void Viewer::setLayout(Layout value) {
    display.layout = value;
    if (library.paths.size() < 2)
        display.layout = Layout::Single;
    if (value != Layout::Columns)
        camera.pan[1] = camera.pan[0];
}
void Viewer::remove() {
    if (library.selected[0] < 0)
        return;
    remember();
    library.erase(library.selected[0]);
    if (library.selected[1] < 0)
        setLayout(Layout::Single);
}
void Viewer::clear() {
    if (library.paths.empty())
        return;
    remember();
    library = {};
    playing = false;
    time = 0;
    fit = true;
    setLayout(Layout::Single);
}
void Viewer::dialog(bool save) {
    try {
        if (save) {
            auto dest = pfd::save_file("Export session", "", {"Bak-Tsiu session", "*.bts"}, true).result();
            if (dest.empty())
                return;
            auto path = fs::u8path(dest);
            if (!sessionPath(path))
                path += L".bts";
            writeSession(path, library);
        } else
            open(pfd::open_file("Open media or session", "", {"Media and session files", "*.*"}, true)
                     .result());
    } catch (const std::exception &e) {
        message = e.what();
    }
}
std::array<double, 2> Viewer::bounds() const {
    double lo = 0, hi = 0;
    bool first = true;
    for (const auto &s : slots)
        if (s.video) {
            lo = first ? s.start : std::min(lo, s.start);
            hi = first ? s.start + s.video->durationSec() : std::max(hi, s.start + s.video->durationSec());
            first = false;
        }
    return {lo, std::max(lo + .001, hi)};
}
void Viewer::tick(double dt) {
    const auto [lo, hi] = bounds();
    if (!slots[0].video && !slots[1].video)
        playing = false;
    if (playing && hi - lo > .001) {
        time += dt;
        if (time >= hi) {
            time = loop ? lo : hi;
            playing = loop;
        }
    }
    time = std::clamp(time, lo, hi);
    for (int side : {0, 1}) {
        auto &s = slots[side];
        if (s.animated && s.image->tick(float(dt)))
            frames[side].dirty = true;
        if (!s.video)
            continue;
        auto &v = *s.video;
        if (v.update(time - s.start, playing)) {
            auto &f = frames[side];
            f.texture = v.texId();
            f.pixels = {v.width(), v.height()};
            f.displaySize = Vec2f(f.pixels);
            f.dirty = true;
        }
        if (!v.error.empty())
            s.error = v.error;
    }
}
void Viewer::fitView() {
    const bool pair = display.layout != Layout::Single && frames[1].texture;
    auto ref = pair ? glm::max(frames[0].displaySize, frames[1].displaySize) : frames[0].displaySize;
    float width = canvas.x;
    if (pair && display.layout == Layout::Columns)
        width *= std::min(display.split, 1 - display.split);
    camera.scale = std::clamp(std::min(width / ref.x, canvas.y / ref.y), .001f, 1024.f);
    camera.pan = {Vec2f(0), Vec2f(0)};
}
void Viewer::transport() {
    auto [lo, hi] = bounds();
    if (ImGui::Button(playing ? "Pause" : "Play")) {
        if (time >= hi)
            time = lo;
        playing = !playing;
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button,
                          ImGui::GetStyleColorVec4(loop ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg));
    if (ImGui::Button("Loop"))
        loop = !loop;
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::Button("Close")) {
        clear();
        return;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(72.f, ImGui::GetContentRegionAvail().x - 135));
    ImGui::SliderScalar("##time", ImGuiDataType_Double, &time, &lo, &hi, "");
    if (slots[0].video && slots[1].video) {
        auto left = ImGui::GetItemRectMin(), right = ImGui::GetItemRectMax();
        for (int i : {0, 1}) {
            auto x = [&](double t) { return left.x + float((t - lo) / (hi - lo)) * (right.x - left.x); };
            ImGui::GetWindowDrawList()->AddRectFilled(
                {x(slots[i].start), left.y + 2},
                {x(slots[i].start + slots[i].video->durationSec()), right.y - 2},
                i ? IM_COL32(242, 140, 51, 60) : IM_COL32(64, 204, 191, 60), 2);
        }
    }
    if (ImGui::IsItemActivated()) {
        resumeAfterScrub = playing;
        playing = false;
    }
    if (ImGui::IsItemDeactivated())
        playing = resumeAfterScrub;
    ImGui::SameLine();
    ImGui::Text("%s / %s", timestamp(time).c_str(), timestamp(hi).c_str());
    if (slots[0].video && slots[1].video)
        for (int i : {0, 1}) {
            ImGui::PushID(i);
            if (i)
                ImGui::SameLine();
            ImGui::TextUnformatted(i ? "Right offset" : "Left offset");
            ImGui::SameLine();
            const double step = slots[i].video->frameDurationSec();
            if (ImGui::SmallButton("<"))
                slots[i].start -= step;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(92);
            ImGui::DragScalar("##offset", ImGuiDataType_Double, &slots[i].start,
                              float(step * (ImGui::GetIO().KeyShift ? .75 : 4)), nullptr, nullptr, "%.3f s");
            ImGui::SameLine();
            if (ImGui::SmallButton(">"))
                slots[i].start += step;
            ImGui::PopID();
        }
}

void Viewer::input() {
    auto &io = ImGui::GetIO();
    auto key = [](int k) { return ImGui::IsKeyPressed(k, false); };
    const bool video = slots[0].video || slots[1].video;
    const int side = display.layout == Layout::Columns && cursor.x > canvas.x * display.split ? 1 : 0;
    Vec2f center = canvas * .5f;
    if (display.layout == Layout::Columns)
        center.x = canvas.x * (side ? (1 + display.split) * .5f : display.split * .5f);
    const bool hovering =
        cursor.x >= 0 && cursor.y >= 0 && cursor.x < canvas.x && cursor.y < canvas.y && !io.WantCaptureMouse;
    if (!ImGui::IsMouseDown(1) || ImGui::IsMouseDown(0) || ImGui::IsMouseDown(2) || io.KeyShift ||
        !glfwGetWindowAttrib(window, GLFW_FOCUSED) || glfwGetWindowAttrib(window, GLFW_MAXIMIZED)) {
        windowDrag.reset();
    } else if (windowDrag || (hovering && ImGui::IsMouseClicked(1))) {
        POINT point;
        if (GetCursorPos(&point)) {
            const Vec2i screen(point.x, point.y);
            int x, y;
            glfwGetWindowPos(window, &x, &y);
            if (!windowDrag)
                windowDrag = WindowDrag{screen, {x, y}};
            // Moving the window changes client coordinates even if the pointer stays still.
            const auto target = windowDrag->position(screen, io.MouseDragThreshold);
            if (windowDrag->pastThreshold && (target.x != x || target.y != y))
                glfwSetWindowPos(window, target.x, target.y);
        }
    }
    auto zoom = [&](float factor) {
        fit = false;
        camera.zoom(factor, cursor, center);
    };
    if (!io.WantTextInput && ImGui::GetCurrentContext()->OpenPopupStack.empty()) {
        if (key(GLFW_KEY_F1))
            help = !help;
        if (key(GLFW_KEY_TAB))
            inspector = !inspector;
        if (io.KeyCtrl) {
            if (video && io.KeyShift) {
                if (key(GLFW_KEY_RIGHT) || key('R'))
                    library.cycle(0, 1);
                if (key(GLFW_KEY_LEFT) || key('L'))
                    library.cycle(0, -1);
            }
            if (key('O'))
                dialog(false);
            if (key('E'))
                dialog(true);
            if (key('W') && io.KeyShift)
                clear();
            if (key('Z') && !history.empty()) {
                library = std::move(history.back());
                history.pop_back();
                fontsDirty = true;
            }
        } else {
            if (key('S'))
                setLayout(display.layout == Layout::Split ? Layout::Single : Layout::Split);
            if (key('C')) {
                if (io.KeyAlt)
                    camera.pan[side] = camera.pan[1 - side];
                else
                    setLayout(display.layout == Layout::Columns ? Layout::Single : Layout::Columns);
            }
            if ((video || display.layout != Layout::Single) && (key('X') || key(GLFW_KEY_UP)))
                swap();
            if (key('D') || (!video && key(GLFW_KEY_RIGHT)))
                library.cycle(0, 1);
            if (key('A') || (!video && key(GLFW_KEY_LEFT)))
                library.cycle(0, -1);
            if (key('W'))
                display.markers = !display.markers;
            if (key('Q'))
                display.smooth = !display.smooth;
            if (key('F') || key('/') || key(GLFW_KEY_KP_DIVIDE)) {
                fit = io.KeyShift;
                camera = {};
            }
            if (key('=') || key(GLFW_KEY_KP_ADD))
                zoom(2);
            if (key('-') || key(GLFW_KEY_KP_SUBTRACT))
                zoom(.5f);
            if ((key(GLFW_KEY_DELETE) || key(GLFW_KEY_BACKSPACE)) && !library.paths.empty())
                confirmRemove = true;
            if (key(GLFW_KEY_F5))
                refresh(0);
            if (video) {
                const auto &v = slots[0].video ? slots[0].video : slots[1].video;
                if (key(' ')) {
                    if (time >= bounds()[1])
                        time = bounds()[0];
                    playing = !playing;
                }
                if (key('L'))
                    loop = !loop;
                if (key('R'))
                    time = bounds()[0];
                if (key(GLFW_KEY_RIGHT))
                    time += 5;
                if (key(GLFW_KEY_LEFT))
                    time -= 5;
                if (key(',') || key('.')) {
                    playing = false;
                    time += (key('.') ? 1 : -1) * v->frameDurationSec();
                }
            }
            if (hovering && key('Z')) {
                beforeSniper = camera;
                sniper = true;
                zoom(72.f / camera.scale);
            }
        }
    }
    if (sniper && !ImGui::IsKeyDown('Z')) {
        camera = beforeSniper;
        sniper = false;
    }
    if (!ImGui::IsMouseDown(0))
        splitting = false;
    if (hovering && display.layout != Layout::Single && ImGui::IsMouseClicked(0))
        splitting = true;
    if (splitting || (hovering && display.layout != Layout::Single &&
                      std::abs(cursor.x - canvas.x * display.split) < canvas.x * .01f))
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (splitting) {
        display.split = std::clamp(cursor.x / canvas.x, .02f, .98f);
        return;
    }
    if (scrubbing && !ImGui::IsMouseDown(0)) {
        scrubbing = false;
        playing = resumeAfterScrub;
    }
    if (!hovering)
        return;
    if (video && ImGui::IsMouseDoubleClicked(0)) {
        scrubbing = false;
        playing = !playing;
        if (playing && time >= bounds()[1])
            time = bounds()[0];
    } else if (video && display.layout == Layout::Single && ImGui::IsMouseDragging(0) &&
               !ImGui::IsMouseDown(1)) {
        if (!scrubbing) {
            scrubbing = true;
            resumeAfterScrub = playing;
            playing = false;
        }
        time += io.MouseDelta.x * (bounds()[1] - bounds()[0]) / canvas.x;
    }
    if (io.MouseWheel)
        zoom(std::pow(1.12f, io.MouseWheel));
    if (!io.KeyCtrl || !ImGui::IsMouseDown(2))
        zoomAnchorLocked = false;
    if (io.KeyCtrl && ImGui::IsMouseDown(2)) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
        if (!zoomAnchorLocked) {
            zoomAnchor = cursor;
            zoomCenter = center;
            zoomAnchorLocked = true;
        }
        fit = false;
        camera.zoom(std::clamp(1.f + (io.MouseDelta.x - io.MouseDelta.y) * .003f, .25f, 4.f), zoomAnchor,
                    zoomCenter);
    } else if (display.layout == Layout::Single && ImGui::IsMouseDown(0) && ImGui::IsMouseDown(1)) {
        zoom(std::max(.01f, 1.f - std::nearbyint(io.MouseDelta.y) * .0078125f));
    } else if (ImGui::IsMouseDown(2)) {
        fit = false;
        Vec2f delta(io.MouseDelta.x, io.MouseDelta.y);
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        if (io.KeyAlt && display.layout == Layout::Columns) {
            delta += panResidual;
            auto snapped = glm::round(delta / camera.scale) * camera.scale;
            panResidual = delta - snapped;
            delta = snapped;
        }
        camera.pan[side] += delta;
        if (!io.KeyAlt || display.layout != Layout::Columns)
            camera.pan[1 - side] += delta;
    } else if (ImGui::IsMouseDown(1) && video && io.KeyShift) {
        time += io.MouseDelta.x * (bounds()[1] - bounds()[0]) / canvas.x;
    }
}
void Viewer::overlays() {
    auto *draw = ImGui::GetBackgroundDrawList();
    const bool pair = display.layout != Layout::Single && frames[1].texture;
    if ((!pair && !slots[0].video) || !frames[0].texture)
        return;
    draw->PushClipRect({0, top}, {canvas.x, top + canvas.y}, true);
    if (display.names)
        for (int side = 0; side < (pair ? 2 : 1); ++side) {
            const float boundary = pair ? canvas.x * display.split : canvas.x;
            draw->PushClipRect({side ? boundary : 0, top}, {side ? canvas.x : boundary, top + canvas.y},
                               true);
            auto text = filename(slots[side].path);
            auto extent = ImGui::CalcTextSize(text.c_str());
            float x =
                side ? std::max(boundary + 8, canvas.x - panel - ImGui::GetFontSize() - extent.x - 12) : 10;
            draw->AddRectFilled({x - 4, top + 5}, {x + extent.x + 4, top + extent.y + 9},
                                IM_COL32(47, 47, 47, 128), 0);
            draw->AddText({x, top + 7}, IM_COL32_WHITE, text.c_str());
            draw->PopClipRect();
        }
    if (pair && display.markers && display.difference == 2) {
        const float y = top + canvas.y - 22;
        draw->AddText({12, y - 3}, IM_COL32_WHITE, "low");
        for (int i = 0; i < 150; ++i) {
            float t = i / 149.f;
            auto color =
                ImGui::ColorConvertFloat4ToU32({t, std::sin(3.14159265f * t), std::cos(1.04719755f * t), 1});
            draw->AddRectFilled({40.f + i, y}, {41.f + i, y + 12}, color);
        }
        draw->AddText({198, y - 3}, IM_COL32_WHITE, "high");
    }
    draw->PopClipRect();
}
void Viewer::frame(double dt) {
    const bool wasPlaying = playing;
    sync();
    updateFonts();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    auto &io = ImGui::GetIO();
    toolbar();
    const bool video = slots[0].video || slots[1].video;
    footer = 20 + (video ? (slots[1].video && slots[0].video ? 60 : 36) : 0);
    const float handle = ImGui::GetFontSize();
    const float width = std::min(250.f, io.DisplaySize.x * .45f);
    bool overHandle = io.MousePos.x >= io.DisplaySize.x - handle;
    bool atPanel = io.MousePos.x >= io.DisplaySize.x - handle - width;
    bool inBody = io.MousePos.y >= top && io.MousePos.y < io.DisplaySize.y - footer;
    peek = inBody && (overHandle || (peek && atPanel));
    if (inspector || peek)
        panel = width;
    else
        panel = 0;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(0, 0));
    region("Property handle", io.DisplaySize.x - handle, top, handle, io.DisplaySize.y - top - footer);
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    if (ImGui::Button(inspector ? ":\n}\n:" : ":\n{\n:", {handle, -1}))
        inspector = !inspector;
    ImGui::PopStyleColor();
    ImGui::End();
    ImGui::PopStyleVar(2);
    canvas = glm::max(Vec2f(1), Vec2f(io.DisplaySize.x, io.DisplaySize.y - top - footer));
    cursor = {io.MousePos.x, io.MousePos.y - top};
    if (inspector || peek) {
        region("Inspector", canvas.x - panel - handle, top, panel, canvas.y);
        properties();
        ImGui::End();
    }
    if (video) {
        region("VideoTransport", 0, io.DisplaySize.y - footer, io.DisplaySize.x, footer - 20);
        transport();
        ImGui::End();
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {4, 2});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {0, 0});
    region("Status", 0, io.DisplaySize.y - 20, io.DisplaySize.x, 20);
    ImGui::PopStyleVar(2);
    if (!message.empty()) {
        ImGui::TextUnformatted(message.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Dismiss"))
            message.clear();
    } else {
        if (camera.scale > 1)
            ImGui::Text("%.1fx", camera.scale);
        else
            ImGui::Text("%.2f%%", 100 * camera.scale);
        for (int i : {0, 1}) {
            const auto &s = slots[i];
            if (s.path.empty())
                continue;
            ImGui::SameLine();
            const auto label = display.names ? filename(s.path) : std::string(i ? "Right" : "Left");
            if (!s.error.empty())
                ImGui::Text("%s: %s", label.c_str(), s.error.c_str());
            else if (!frames[i].texture)
                ImGui::Text("Opening %s...", label.c_str());
            else {
                char buf[160];
                auto &f = frames[i];
                auto px = renderer.samples[i].position;
                std::snprintf(buf, sizeof(buf), "%d x %d", f.pixels.x, f.pixels.y);
                std::string text = buf;
                if (s.video) {
                    std::snprintf(buf, sizeof(buf), "  %.2f s", s.video->durationSec());
                    text += buf;
                }
                if (s.video || frames[1].texture) {
                    std::snprintf(buf, sizeof(buf), "  %.2f MiB", s.bytes / 1048576.);
                    text += buf;
                }
                if (px.x >= 0) {
                    std::snprintf(buf, sizeof(buf), "  (%d, %d)", px.x, px.y);
                    text += buf;
                }
                if (i)
                    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x -
                                         ImGui::CalcTextSize(text.c_str()).x);
                ImGui::TextUnformatted(text.c_str());
            }
        }
    }
    ImGui::End();
    if (fit)
        fitView();
    input();
    tick(playing && !wasPlaying ? 0 : dt);
    overlays();
    if (!sized && frames[0].texture) {
        sized = true;
        int width, height;
        glfwGetWindowSize(window, &width, &height);
        const auto size = frames[0].displaySize;
        const auto *screen = glfwGetVideoMode(glfwGetPrimaryMonitor());
        if (screen && !glfwGetWindowAttrib(window, GLFW_MAXIMIZED)) {
            float aspect = size.x / size.y;
            float w = std::sqrt(float(width) * height * aspect);
            float h = w / aspect;
            float scale = std::min({1.f, screen->width * .95f / w, screen->height * .90f / h});
            glfwSetWindowSize(window, std::clamp(int(std::round(w * scale)), 640, 8192),
                              std::clamp(int(std::round(h * scale)), 360, 8192));
        }
    }
    if (io.MouseDelta.x || io.MouseDelta.y || io.MouseWheel || ImGui::IsAnyMouseDown() ||
        std::any_of(std::begin(io.KeysDownDuration), std::end(io.KeysDownDuration),
                    [](float age) { return age == 0; }))
        settle = 3;
    io.MouseDrawCursor = ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeAll;
    ImGui::Render();
    const Vec2f factor(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    Camera physical = camera;
    physical.scale *= factor.x;
    for (auto &p : physical.pan)
        p *= factor;
    renderer.draw(frames, display, physical, {0, int(footer * factor.y)}, Vec2i(canvas * factor),
                  cursor * factor, inspector || peek);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
void Viewer::run(Layout initial) {
    if (initial != Layout::Single)
        setLayout(initial);
    double previous = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
            glfwWaitEvents();
            previous = glfwGetTime();
            continue;
        }
        const double now = glfwGetTime();
        frame(std::min(now - previous, .25));
        previous = now;
        glfwSwapBuffers(window);
        if (settle > 0)
            --settle;
        if (!settle && !playing && !slots[0].animated && !slots[1].animated && !ImGui::IsAnyMouseDown()) {
            // A posted decode completion also wakes this wait. Give ImGui one more frame
            // after input for layout, selection changes, tooltips and released buttons.
            glfwWaitEvents();
        }
    }
}
} // namespace baktsiu
