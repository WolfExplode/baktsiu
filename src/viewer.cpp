#include "viewer.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <GLFW/glfw3.h>
#include <portable_file_dialogs.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <windows.h>

namespace fs = std::filesystem;
namespace baktsiu {
namespace {
constexpr int fixed =
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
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
                               SizeofResource(nullptr, resource), 16, &body);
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
    if (count >= 2)
        library.select(display.layout == Layout::Single ? 0 : 1, int(count));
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
    if (playing) {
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
void Viewer::menus() {
    if (!ImGui::BeginMainMenuBar())
        return;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Open media or session...", "Ctrl+O"))
            dialog(false);
        if (ImGui::MenuItem("Export session...", "Ctrl+E"))
            dialog(true);
        if (ImGui::MenuItem("Reload selected", "F5"))
            refresh(0);
        if (ImGui::MenuItem("Remove selected", "Del"))
            remove();
        if (ImGui::MenuItem("Clear list", "Ctrl+Shift+W"))
            clear();
        if (ImGui::MenuItem("Undo list change", "Ctrl+Z", false, !history.empty())) {
            library = std::move(history.back());
            history.pop_back();
            fontsDirty = true;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Fit to window", "Shift+F"))
            fit = true;
        if (ImGui::MenuItem("Actual pixels", "F")) {
            fit = false;
            camera = {};
        }
        ImGui::MenuItem("Show filenames", nullptr, &display.names);
        ImGui::MenuItem("Linear filtering", "Q", &display.smooth);
        ImGui::MenuItem("Tile image", nullptr, &display.tile);
        if (ImGui::MenuItem("Synchronize column offsets", "Alt+C"))
            camera.pan[1] = camera.pan[0];
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Color")) {
        ImGui::SetNextItemWidth(160);
        if (ImGui::SliderFloat("Exposure", &display.exposure, -8, 8, "%.1f EV"))
            frames[0].dirty = frames[1].dirty = true;
        ImGui::SetNextItemWidth(160);
        ImGui::SliderFloat("Gamma", &display.gamma, 1, 2.8f, "%.2f");
        ImGui::Checkbox("ACES tone mapping", &display.tone);
        ImGui::Combo("Channel", &display.channel, "RGB\0Red\0Green\0Blue\0Luminance\0L*\0a*\0b*\0Alpha\0");
        ImGui::Combo("Output", &display.output, "sRGB\0Display P3\0BT.2020\0");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Warnings")) {
        ImGui::Checkbox("Show warnings (W)", &display.markers);
        ImGui::Combo("Compare", &display.difference, "Off\0Difference\0Heatmap\0");
        ImGui::Checkbox("Underflow", &display.shadows);
        ImGui::Checkbox("Overflow", &display.highlights);
        ImGui::EndMenu();
    }
    ImGui::Separator();
    for (const auto &[label, layout] :
         {std::pair{"Single", Layout::Single}, {"Split", Layout::Split}, {"Columns", Layout::Columns}})
        if (ImGui::MenuItem(label, nullptr, display.layout == layout))
            setLayout(layout);
    ImGui::Separator();
    ImGui::MenuItem("Inspector", "Tab", &inspector);
    ImGui::MenuItem("Help", "F1", &help);
    top = ImGui::GetWindowHeight();
    ImGui::EndMainMenuBar();
}
void Viewer::properties() {
    ImGui::TextUnformatted("Media");
    ImGui::SameLine();
    if (ImGui::SmallButton("Open..."))
        dialog(false);
    ImGui::Separator();
    ImGui::BeginChild("files", {0, std::max(85.f, ImGui::GetContentRegionAvail().y * .4f)}, true);
    ImGuiListClipper clip(int(library.paths.size()));
    while (clip.Step())
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            ImGui::PushID(i);
            const char *side = library.selected[0] == i ? "L" : library.selected[1] == i ? "R" : " ";
            const auto label = std::string(side) + "   " + filename(library.paths[i]);
            if (ImGui::Selectable(label.c_str(), library.selected[0] == i))
                library.select(0, i);
            if (ImGui::IsItemClicked(1)) {
                library.select(1, i);
                if (display.layout == Layout::Single)
                    setLayout(Layout::Split);
            }
            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("MEDIA", &i, sizeof(i));
                ImGui::TextUnformatted(label.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const auto *p = ImGui::AcceptDragDropPayload("MEDIA")) {
                    remember();
                    library.move(*static_cast<const int *>(p->Data), i);
                }
                ImGui::EndDragDropTarget();
            }
            ImGui::PopID();
        }
    ImGui::EndChild();
    for (int i : {0, 1}) {
        if (!frames[i].texture)
            continue;
        auto &f = frames[i];
        ImGui::PushID(i);
        ImGui::Separator();
        ImGui::Text("%s   %d x %d   %.2f MiB", i ? "Right" : "Left", f.pixels.x, f.pixels.y,
                    slots[i].bytes / 1048576.0);
        const Vec2i previousProfile(f.encoding, f.primaries);
        if (ImGui::Combo("Encoding", &f.encoding, "Linear\0BT.2020\0HLG\0PQ\0BT.709\0sRGB\0"))
            f.dirty = true;
        if (ImGui::Combo("Primaries", &f.primaries, "BT.709\0Display P3\0BT.2020\0ACES AP0\0ACES AP1\0"))
            f.dirty = true;
        if (previousProfile != Vec2i(f.encoding, f.primaries))
            inputProfiles[slots[i].path] = {f.encoding, f.primaries};
        ImGui::Checkbox("Mirror", &f.flipX);
        ImGui::SameLine();
        ImGui::Checkbox("Flip", &f.flipY);
        if (slots[i].video)
            ImGui::InputDouble("Start (s)", &slots[i].start, .01, 1, "%.3f");
        const auto &sample = renderer.samples[i];
        if (sample.position.x >= 0)
            ImGui::Text("(%d, %d) AP1  %.3f  %.3f  %.3f", sample.position.x, sample.position.y, sample.rgba.r,
                        sample.rgba.g, sample.rgba.b);
        if (renderer.supportsHistogram()) {
            const auto &h = renderer.histograms[i];
            for (int c : {0, 1, 2}) {
                ImGui::PushID(c);
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(c == 0 ? .9f : .3f, c == 1 ? .85f : .3f,
                                                                     c == 2 ? .95f : .3f, 1));
                ImGui::PlotHistogram(
                    "##hist",
                    [](void *ptr, int n) { return std::log1p(float(static_cast<const int *>(ptr)[n])); },
                    const_cast<int *>(h.data() + 256 * c), 256, 0, nullptr, 0, FLT_MAX, {0, 22});
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
        }
        ImGui::PopID();
    }
}
void Viewer::transport() {
    auto [lo, hi] = bounds();
    if (ImGui::SmallButton(playing ? "Pause" : "Play")) {
        if (time >= hi)
            time = lo;
        playing = !playing;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Restart"))
        time = lo;
    ImGui::SameLine();
    ImGui::Checkbox("Loop", &loop);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(72.f, ImGui::GetContentRegionAvail().x - 135));
    ImGui::SliderScalar("##time", ImGuiDataType_Double, &time, &lo, &hi, "%.3f s");
    if (ImGui::IsItemActivated()) {
        resumeAfterScrub = playing;
        playing = false;
    }
    if (ImGui::IsItemDeactivated())
        playing = resumeAfterScrub;
    ImGui::SameLine();
    ImGui::Text("/ %.3f s", hi);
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
    auto zoom = [&](float factor) {
        fit = false;
        camera.zoom(factor, cursor, center);
    };
    if (!io.WantTextInput) {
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
                    camera.pan[1] = camera.pan[0];
                else
                    setLayout(display.layout == Layout::Columns ? Layout::Single : Layout::Columns);
            }
            if (key('X') || key(GLFW_KEY_UP))
                swap();
            if (key('D') || (!video && key(GLFW_KEY_RIGHT)))
                library.cycle(display.layout == Layout::Single ? 0 : 1, 1);
            if (key('A') || (!video && key(GLFW_KEY_LEFT)))
                library.cycle(display.layout == Layout::Single ? 0 : 1, -1);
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
            if (key(GLFW_KEY_DELETE) || key(GLFW_KEY_BACKSPACE))
                remove();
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
                zoom(80.f / camera.scale);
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
        splitting = std::abs(cursor.x - canvas.x * display.split) < 9;
    if (splitting) {
        display.split = std::clamp(cursor.x / canvas.x, .03f, .97f);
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
    } else if (video && display.layout != Layout::Split && ImGui::IsMouseDragging(0) &&
               !ImGui::IsMouseDown(1)) {
        if (!scrubbing) {
            scrubbing = true;
            resumeAfterScrub = playing;
            playing = false;
        }
        time += io.MouseDelta.x * (bounds()[1] - bounds()[0]) / canvas.x;
    }
    if (io.MouseWheel)
        zoom(std::pow(1.2f, io.MouseWheel));
    if ((io.KeyCtrl && ImGui::IsMouseDown(2)) || (ImGui::IsMouseDown(0) && ImGui::IsMouseDown(1))) {
        zoom(std::exp(-io.MouseDelta.y * .014f));
    } else if (ImGui::IsMouseDown(2)) {
        fit = false;
        Vec2f delta(io.MouseDelta.x, io.MouseDelta.y);
        camera.pan[side] += delta;
        if (!io.KeyAlt || display.layout != Layout::Columns)
            camera.pan[1 - side] += delta;
    } else if (ImGui::IsMouseDown(1) && video && io.KeyShift) {
        time += io.MouseDelta.x * (bounds()[1] - bounds()[0]) / canvas.x;
    } else if (ImGui::IsMouseDragging(1) && !io.KeyShift) {
        const auto drag = ImGui::GetMouseDragDelta(1);
        int x, y;
        glfwGetWindowPos(window, &x, &y);
        glfwSetWindowPos(window, x + int(drag.x), y + int(drag.y));
        ImGui::ResetMouseDragDelta(1);
    }
}
void Viewer::overlays() {
    auto *draw = ImGui::GetBackgroundDrawList();
    const bool pair = display.layout != Layout::Single && frames[1].texture;
    if (!pair || !frames[0].texture)
        return;
    draw->PushClipRect({0, top}, {canvas.x, top + canvas.y}, true);
    if (display.names)
        for (int side : {0, 1}) {
            const float boundary = canvas.x * display.split;
            draw->PushClipRect({side ? boundary : 0, top}, {side ? canvas.x : boundary, top + canvas.y},
                               true);
            auto text = filename(slots[side].path);
            auto extent = ImGui::CalcTextSize(text.c_str());
            float x = side ? std::max(boundary + 8, canvas.x - extent.x - 12) : 10;
            draw->AddRectFilled({x - 4, top + 5}, {x + extent.x + 4, top + extent.y + 9},
                                IM_COL32(14, 16, 19, 210), 3);
            draw->AddText({x, top + 7}, IM_COL32_WHITE, text.c_str());
            draw->PopClipRect();
        }
    if (display.markers && display.difference == 2) {
        const float y = top + canvas.y - 22;
        for (int i = 0; i < 120; ++i) {
            float t = i / 119.f;
            auto color =
                ImGui::ColorConvertFloat4ToU32({t, std::sin(3.14159265f * t), std::cos(1.04719755f * t), 1});
            draw->AddRectFilled({10.f + i, y}, {11.f + i, y + 5}, color);
        }
        draw->AddText({10, y - 18}, IM_COL32_WHITE, "Difference");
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
    menus();
    const bool video = slots[0].video || slots[1].video;
    footer = ImGui::GetFrameHeightWithSpacing() * (video ? 2 : 1) + 10;
    panel = inspector ? std::min(305.f, io.DisplaySize.x * .40f) : 0.f;
    canvas = glm::max(Vec2f(1), Vec2f(io.DisplaySize.x - panel, io.DisplaySize.y - top - footer));
    cursor = {io.MousePos.x, io.MousePos.y - top};
    if (inspector) {
        region("Inspector", canvas.x, top, panel, canvas.y);
        properties();
        ImGui::End();
    }
    region("Status", 0, io.DisplaySize.y - footer, io.DisplaySize.x, footer);
    if (video)
        transport();
    if (!message.empty()) {
        ImGui::TextUnformatted(message.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Dismiss"))
            message.clear();
    } else {
        ImGui::Text("%.1f%%", 100 * camera.scale);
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
            else
                ImGui::Text("  %s  %d x %d", label.c_str(), frames[i].pixels.x, frames[i].pixels.y);
        }
    }
    ImGui::End();
    if (help) {
        ImGui::SetNextWindowSize({435, 0}, ImGuiCond_Appearing);
        ImGui::Begin("Controls", &help, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::TextUnformatted(
            "Open files   Ctrl+O or drop onto the window\nExport session   Ctrl+E\nSplit / columns   S / "
            "C\nChoose left / right   Left / right click a media row\nCycle / exchange   A, D / X\nPan   "
            "Middle drag (Alt for one column)\nZoom   Wheel or Ctrl+middle drag\nActual pixels / fit   F / "
            "Shift+F\nPixel sniper   Hold Z\nPlay / loop / restart   Space / L / R\nStep one frame   , or "
            ".\nSeek five seconds   Left / right arrow\nScrub   Shift+right drag");
        ImGui::End();
    }
    if (fit)
        fitView();
    input();
    tick(playing && !wasPlaying ? 0 : dt);
    if (library.paths.empty()) {
        ImGui::SetNextWindowPos({canvas.x * .5f, top + canvas.y * .5f}, ImGuiCond_Always, {.5f, .5f});
        ImGui::Begin("Open", nullptr,
                     fixed | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground);
        ImGui::TextUnformatted("Drop images or videos to compare");
        if (ImGui::Button("Open files..."))
            dialog(false);
        ImGui::End();
    }
    overlays();
    if (!sized && frames[0].texture) {
        sized = true;
        int width, height;
        glfwGetWindowSize(window, &width, &height);
        const auto size = frames[0].displaySize;
        const auto *screen = glfwGetVideoMode(glfwGetPrimaryMonitor());
        if (screen && !glfwGetWindowAttrib(window, GLFW_MAXIMIZED)) {
            const float scale = std::min(width / size.x, (screen->height * .80f - top - footer) / size.y);
            glfwSetWindowSize(window, std::max(540, int(size.x * scale)),
                              std::max(340, int(size.y * scale + top + footer)));
        }
    }
    if (io.MouseDelta.x || io.MouseDelta.y || io.MouseWheel || ImGui::IsAnyMouseDown() ||
        std::any_of(std::begin(io.KeysDownDuration), std::end(io.KeysDownDuration),
                    [](float age) { return age == 0; }))
        settle = 3;
    ImGui::Render();
    const Vec2f factor(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    Camera physical = camera;
    physical.scale *= factor.x;
    for (auto &p : physical.pan)
        p *= factor;
    renderer.draw(frames, display, physical, {0, int(footer * factor.y)}, Vec2i(canvas * factor),
                  cursor * factor, inspector);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
void Viewer::run(Layout initial) {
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
