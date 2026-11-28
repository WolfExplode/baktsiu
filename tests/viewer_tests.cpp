#include "comparison.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_internal.h"
#include "library.h"
#include "media_loader.h"
#include "video_source.h"
#include "viewer.h"
#include <GLFW/glfw3.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <numeric>
#include <windows.h>

using namespace baktsiu;
namespace fs = std::filesystem;
void check(bool good, const char *why) {
    if (!good)
        throw std::runtime_error(why);
}
struct Temp {
    fs::path dir = fs::temp_directory_path() / ("baktsiu-test-" + std::to_string(GetCurrentProcessId()));
    Temp() { fs::create_directory(dir); }
    ~Temp() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};
void libraryTests(const fs::path &dir) {
    Library lib;
    for (int i = 0; i < 310; ++i)
        lib.append({(dir / std::to_string(i)).u8string()});
    lib.cycle(0, 1);
    check(lib.selected[0] == 1 && lib.selected[1] == 2, "cycle advances both on a collision");
    lib.select(0, 301);
    lib.move(301, 2);
    check(lib.selected[0] == 2 && fs::u8path(lib.paths[2]).filename() == "301", "large list reorder");
    lib.erase(0);
    lib.cycle(1, 1);
    check(lib.selected[0] != lib.selected[1], "distinct selections");
    auto file = dir / L"比較.bts";
    writeSession(file, lib);
    check(readSession(file) == lib.paths, "session round trip");
    std::ofstream(file)
        << R"({"asset":{"generator":"baktsiu","version":"2.0"},"images":[{"uri":"local.png"}]})";
    check(fs::u8path(readSession(file).at(0)) == dir / "local.png", "relative legacy session");
    std::ofstream(file) << "{}";
    bool rejected = false;
    try {
        readSession(file);
    } catch (const std::exception &) {
        rejected = true;
    }
    check(rejected, "malformed session");
}
GLuint solid(unsigned char r, unsigned char g, unsigned char b) {
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    std::vector<unsigned char> pixels;
    for (int i = 0; i < 17 * 19; ++i)
        pixels.insert(pixels.end(), {r, g, b, 255});
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 17, 19, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    return tex;
}
std::array<unsigned char, 4> pixel(int x, int y) {
    std::array<unsigned char, 4> p{};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    return p;
}
void compareTests() {
    Comparison renderer;
    std::array<Frame, 2> f;
    f[0].texture = solid(255, 0, 0);
    f[1].texture = solid(0, 0, 255);
    for (auto &frame : f) {
        frame.pixels = {17, 19};
        frame.displaySize = Vec2f(frame.pixels);
    }
    Camera camera;
    camera.scale = 2;
    Display d;
    d.layout = Layout::Split;
    auto draw = [&] { renderer.draw(f, d, camera, {0, 0}, {64, 64}, {-100, -100}, true); };
    draw();
    auto left = pixel(25, 32), right = pixel(38, 32);
    check(left[0] > 240 && left[2] < 20 && right[2] > 240 && right[0] < 20, "split comparison colors");
    if (renderer.supportsHistogram())
        for (const auto &bins : renderer.histograms)
            check(std::accumulate(bins.begin(), bins.end(), 0) == 3 * 17 * 19, "histogram edge workgroups");
    d.layout = Layout::Columns;
    draw();
    check(pixel(16, 32)[0] > 240 && pixel(48, 32)[2] > 240, "column composition");
    d.layout = Layout::Single;
    draw();
    check(pixel(38, 32)[0] > 240, "single composition");
    d.layout = Layout::Split;
    d.markers = true;
    d.difference = 2;
    draw();
    check(pixel(25, 32) != left, "heatmap");
    check(glGetError() == GL_NO_ERROR, "OpenGL render state");
    for (auto &frame : f)
        glDeleteTextures(1, &frame.texture);
}
void imageTest(const fs::path &dir) {
    auto path = dir / L"透明.svg";
    std::ofstream(path)
        << R"(<svg xmlns="http://www.w3.org/2000/svg" width="7" height="9"><rect width="7" height="9" fill="red"/></svg>)";
    MediaLoader loader;
    loader.request({0, 12, path.u8string()});
    for (int i = 0; i < 100; ++i) {
        auto results = loader.take();
        if (!results.empty()) {
            auto &item = results.front();
            check(item.request.generation == 12 && item.texture && item.texture->upload(),
                  "async Unicode SVG");
            check(item.texture->size() == Vec2f(7, 9), "SVG dimensions");
            return;
        }
        glfwWaitEventsTimeout(.02);
    }
    throw std::runtime_error("image loader did not wake");
}
#ifdef USE_VIDEO
void videoTest(const fs::path &dir, GLFWwindow *window) {
    auto path = dir / L"映像.y4m";
    std::ofstream out(path, std::ios::binary);
    out << "YUV4MPEG2 W16 H16 F2:1 Ip A1:1 C420jpeg\n";
    for (int y : {16, 235, 16, 235}) {
        out << "FRAME\n" << std::string(256, char(y)) << std::string(128, char(128));
    }
    out.close();
    VideoSource source;
    check(source.open(window, path.u8string()), "video initialization");
    for (int n : {0, 1, 2}) {
        bool seen = false;
        for (int i = 0; i < 250 && !seen; ++i) {
            if (source.update(n * .5, false) && source.texId()) {
                GLuint fbo;
                glGenFramebuffers(1, &fbo);
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, source.texId(),
                                       0);
                const auto value = pixel(8, 8)[0];
                seen = n == 1 ? value > 215 : value < 25;
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glDeleteFramebuffers(1, &fbo);
            }
            check(source.error.empty(), "video decode failed");
            glfwWaitEventsTimeout(.01);
        }
        check(seen, "exact video seek output");
    }
    VideoSource right;
    check(right.open(window, path.u8string()), "second video initialization");
    Comparison renderer;
    Display settings;
    settings.layout = Layout::Split;
    Camera camera;
    camera.scale = 2;
    std::array<Frame, 2> pair;
    bool aligned = false;
    for (int i = 0; i < 200 && !aligned; ++i) {
        for (int side : {0, 1}) {
            auto &clip = side ? right : source;
            if (clip.update(side * .5, false)) {
                auto &f = pair[side];
                f.texture = clip.texId();
                f.pixels = {clip.width(), clip.height()};
                f.displaySize = Vec2f(f.pixels);
                f.dirty = true;
            }
        }
        renderer.draw(pair, settings, camera, {0, 0}, {64, 64}, {-1, -1}, false);
        aligned = pair[0].texture && pair[1].texture && pixel(26, 32)[0] < 25 && pixel(38, 32)[0] > 215;
        glfwWaitEventsTimeout(.01);
    }
    check(aligned, "two independently offset video frames");
}
#endif
void viewerTest(const fs::path &dir, GLFWwindow *window) {
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");
    glfwSetWindowSize(window, 800, 560);
    {
        Viewer viewer(window);
        viewer.frame(.016);
        const auto path = (dir / L"透明.svg").u8string();
        viewer.open({path, path});
        bool found = false;
        for (int n = 0; n < 80 && !found; ++n) {
            glfwPollEvents();
            viewer.frame(.016);
            int w, h;
            glfwGetFramebufferSize(window, &w, &h);
            const auto bar = ImGui::FindWindowByName("toolbar");
            check(bar && bar->Active, "original toolbar");
            const auto p = pixel(w / 2 - 2, int((h + 20 - bar->Size.y) / 2));
            found = p[0] > 230 && p[1] < 25;
            glfwWaitEventsTimeout(.01);
        }
        check(found, "actual-size viewer frames with a Unicode media pair");
        auto press = [&](int key) {
            ImGui_ImplGlfw_KeyCallback(window, key, 0, GLFW_PRESS, 0);
            viewer.frame(.016);
            ImGui_ImplGlfw_KeyCallback(window, key, 0, GLFW_RELEASE, 0);
            viewer.frame(.016);
        };
        press(GLFW_KEY_TAB);
        auto pane = ImGui::FindWindowByName("Inspector");
        check(pane && pane->Active, "Tab opens properties");
        press(GLFW_KEY_DELETE);
        const auto confirm = ImGui::FindWindowByName("Close Selected Image");
        check(confirm && confirm->Active, "Delete opens confirmation");
        press(GLFW_KEY_ESCAPE);
        press(GLFW_KEY_F1);
        auto info = ImGui::FindWindowByName("Info");
        check(info && info->Active, "F1 opens original Info dialog");
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}
int main(int argc, char **argv) {
    try {
        Temp tmp;
        libraryTests(tmp.dir);
        WindowDrag drag{{25, 40}, {-75, 10}};
        check(drag.position({27, 41}, 6) == Vec2i(-75, 10), "right click stays below drag threshold");
        check(drag.position({-55, 100}, 6) == Vec2i(-155, 70), "drag tracks pointer across screen origin");
        check(drag.position({-55, 100}, 6) == Vec2i(-155, 70), "stationary pointer holds moved window");
        check(drag.position({27, 41}, 6) == Vec2i(-73, 11), "drag tracks back inside initial threshold");
        check(glfwInit(), "GLFW initialization");
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        const bool fallback = argc > 1 && std::string_view(argv[1]) == "--gl33";
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        GLFWwindow *window = nullptr;
        for (int major : {4, 3}) {
            if (fallback && major == 4)
                continue;
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, major);
            window = glfwCreateWindow(64, 64, "Offscreen regression", nullptr, nullptr);
            if (window)
                break;
        }
        check(window != nullptr, "graphics context");
        glfwMakeContextCurrent(window);
        check(!gl3wInit(), "GL entry points");
        std::cout << "Graphics: " << glGetString(GL_VERSION) << "\n";
        compareTests();
        imageTest(tmp.dir);
#ifdef USE_VIDEO
        check(!GetModuleHandleW(L"libmpv-2.dll"), "image-only work should leave libmpv unloaded");
        videoTest(tmp.dir, window);
#endif
        for (int i = fallback ? 2 : 1; i < argc; ++i) {
            auto path = fs::path(argv[i]);
            auto local = tmp.dir / (std::wstring(L"検証") + path.extension().wstring());
            fs::copy_file(path, local, fs::copy_options::overwrite_existing);
            auto tex = createTextureForFile(local.u8string());
            if (!tex->loadFromFile(local.u8string()) || !tex->upload())
                throw std::runtime_error("Decode failed: " + path.string());
            if (path.stem() == "sample") {
                Comparison renderer;
                std::array<Frame, 2> frames;
                frames[0].texture = tex->id();
                frames[0].pixels = Vec2i(tex->size());
                frames[0].displaySize = tex->size();
                renderer.draw(frames, {}, Camera{}, {0, 0}, {64, 64}, {-1, -1}, false);
                auto rgba = pixel(32, 32);
                if (!(rgba[0] > 170 && rgba[1] < 80 && rgba[2] < 80))
                    throw std::runtime_error(path.string() + " RGB " + std::to_string(rgba[0]) + " " +
                                             std::to_string(rgba[1]) + " " + std::to_string(rgba[2]));
            }
        }
        viewerTest(tmp.dir, window);
        glfwDestroyWindow(window);
        glfwTerminate();
        std::cout << "Media comparison checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
