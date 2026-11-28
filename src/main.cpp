#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "viewer.h"
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <cstdio>
#include <shellapi.h>
#include <stdexcept>
#include <windows.h>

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
            window = glfwCreateWindow(1280, 720, u8"目睭 Bak Tsiu", nullptr, nullptr);
            if (window)
                break;
        }
        if (!window)
            throw std::runtime_error("An OpenGL 3.3 graphics driver is required.");
        HWND hwnd = glfwGetWin32Window(window);
        for (auto size : {ICON_SMALL, ICON_BIG}) {
            int pixels = GetSystemMetrics(size == ICON_SMALL ? SM_CXSMICON : SM_CXICON);
            auto icon = LoadImageW(GetModuleHandleW(nullptr), L"IDI_ICON", IMAGE_ICON, pixels, pixels, LR_SHARED);
            if (icon) SendMessageW(hwnd, WM_SETICON, size, reinterpret_cast<LPARAM>(icon));
        }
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
        ImVec4 *colors = ImGui::GetStyle().Colors;
        colors[ImGuiCol_WindowBg] = ImVec4(0.184f, 0.184f, 0.184f, 1.0f);
        colors[ImGuiCol_MenuBarBg] = colors[ImGuiCol_WindowBg];
        colors[ImGuiCol_FrameBg] = ImVec4(0.187f, 0.321f, 0.418f, 1.0f);
        colors[ImGuiCol_FrameBgActive] = ImVec4(0.288f, 0.485f, 0.637f, 1.0f);
        colors[ImGuiCol_ButtonHovered] = ImVec4(0.137f, 0.663f, 0.812f, 0.75f);
        colors[ImGuiCol_ButtonActive] = ImVec4(0.0f, 0.439f, 0.702f, 0.965f);
        colors[ImGuiCol_TitleBgActive] = ImVec4(0.0f, 0.439f, 0.702f, 1.0f);
        colors[ImGuiCol_Header] = ImVec4(0.0f, 0.439f, 0.702f, 0.5f);
        colors[ImGuiCol_HeaderActive] = colors[ImGuiCol_ButtonActive];
        colors[ImGuiCol_HeaderHovered] = colors[ImGuiCol_ButtonHovered];
        colors[ImGuiCol_TabActive] = colors[ImGuiCol_ButtonActive];
        colors[ImGuiCol_TabHovered] = colors[ImGuiCol_ButtonHovered];
        colors[ImGuiCol_SeparatorActive] = ImVec4(0.0f, 0.439f, 0.702f, 0.8f);
        colors[ImGuiCol_SeparatorHovered] = ImVec4(0.137f, 0.663f, 0.812f, 0.8f);
        colors[ImGuiCol_SliderGrab] = colors[ImGuiCol_ButtonActive];
        colors[ImGuiCol_SliderGrabActive] = colors[ImGuiCol_ButtonHovered];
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
