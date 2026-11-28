#include "viewer.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <GLFW/glfw3.h>
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace baktsiu;
struct Desktop {
    GLFWwindow *window = nullptr;
    bool imgui = false, platform = false, graphics = false;
    ~Desktop() {
        if (graphics)
            ImGui_ImplOpenGL3_Shutdown();
        if (platform)
            ImGui_ImplGlfw_Shutdown();
        if (imgui)
            ImGui::DestroyContext();
        if (window)
            glfwDestroyWindow(window);
        glfwTerminate();
    }
    void open() {
        if (!glfwInit())
            throw std::runtime_error("Could not initialize GLFW.");
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        for (int major : {4, 3}) {
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, major);
            window = glfwCreateWindow(1200, 760, u8"Bak-Tsiu · Media comparison", nullptr, nullptr);
            if (window)
                break;
        }
        if (!window)
            throw std::runtime_error("An OpenGL 3.3 graphics driver is required.");
        glfwSetWindowSizeLimits(window, 540, 340, GLFW_DONT_CARE, GLFW_DONT_CARE);
        glfwMakeContextCurrent(window);
        if (gl3wInit())
            throw std::runtime_error("Could not initialize OpenGL.");
        glfwSwapInterval(1);
        ImGui::CreateContext();
        imgui = true;
        auto &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImGui::StyleColorsDark();
        auto &style = ImGui::GetStyle();
        style.WindowRounding = 0;
        style.FrameRounding = 3;
        style.WindowBorderSize = 0;
        style.Colors[ImGuiCol_MenuBarBg] = {.10f, .12f, .14f, 1};
        style.Colors[ImGuiCol_Header] = {.12f, .32f, .37f, 1};
        platform = ImGui_ImplGlfw_InitForOpenGL(window, true);
        graphics = ImGui_ImplOpenGL3_Init("#version 330");
        if (!platform || !graphics)
            throw std::runtime_error("Could not initialize the viewer interface.");
    }
};
} // namespace
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    using namespace baktsiu;
    try {
        int count = 0;
        auto raw = CommandLineToArgvW(GetCommandLineW(), &count);
        if (!raw)
            return 1;
        std::unique_ptr<wchar_t *, decltype(&LocalFree)> args(raw, LocalFree);
        Layout layout = Layout::Single;
        std::vector<std::string> paths;
        bool options = true;
        for (int i = 1; i < count; ++i) {
            std::wstring_view arg(raw[i]);
            if (options && arg == L"--")
                options = false;
            else if (options && arg == L"--split")
                layout = Layout::Split;
            else if (options && arg == L"--columns")
                layout = Layout::Columns;
            else if (options && (arg == L"--help" || arg == L"-h" || arg == L"--version")) {
                std::puts(arg == L"--version"
                              ? "Bak-Tsiu 1.0.0"
                              : "baktsiu [--split | --columns] [--] [media or .bts files...]");
                return 0;
            } else
                paths.push_back(std::filesystem::path(arg).u8string());
        }
        Desktop desktop;
        desktop.open();
        Viewer viewer(desktop.window);
        viewer.open(paths);
        viewer.run(layout);
        return 0;
    } catch (const std::exception &e) {
        MessageBoxA(nullptr, e.what(), "Bak-Tsiu", MB_OK | MB_ICONERROR);
        return 1;
    }
}
