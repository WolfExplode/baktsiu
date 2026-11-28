#define IMGUI_DEFINE_MATH_OPERATORS
#include "icons_font_awesome5.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "viewer.h"
#include <algorithm>
namespace ImGui {

static ImU32 InvertColorU32(ImU32 in) {
    ImVec4 in4 = ColorConvertU32ToFloat4(in);
    in4.x = 1.f - in4.x;
    in4.y = 1.f - in4.y;
    in4.z = 1.f - in4.z;
    return GetColorU32(in4);
}

void PlotMultiHistograms(const char *label, int num_hists, const char **names, const ImColor *colors,
                         int pixel_counts[], int norm_pixel_count, int values_count, float scale_min,
                         float scale_max, ImVec2 graph_size) {
    const int values_offset = 0;

    ImGuiWindow *window = GetCurrentWindow();
    if (window->SkipItems)
        return;

    ImGuiContext &g = *GImGui;
    const ImGuiStyle &style = g.Style;
    const ImGuiID id = window->GetID(label);

    const ImVec2 label_size = ImGui::CalcTextSize(label, NULL, true);
    if (graph_size.x == 0.0f)
        graph_size.x = CalcItemWidth();
    if (graph_size.y == 0.0f)
        graph_size.y = label_size.y + (style.FramePadding.y * 2);

    const ImRect frame_bb(window->DC.CursorPos, window->DC.CursorPos + ImVec2(graph_size.x, graph_size.y));
    const ImRect inner_bb(frame_bb.Min + style.FramePadding, frame_bb.Max - style.FramePadding);
    const ImRect total_bb(
        frame_bb.Min,
        frame_bb.Max + ImVec2(label_size.x > 0.0f ? style.ItemInnerSpacing.x + label_size.x : 0.0f, 0));
    ItemSize(total_bb, style.FramePadding.y);
    if (!ItemAdd(total_bb, 0)) {
        return;
    }

    RenderFrame(inner_bb.Min, inner_bb.Max, GetColorU32(ImGuiCol_FrameBg), true, 1.0f);

    int res_w = ImMin((int)graph_size.x, values_count);
    int item_count = values_count;

    int v_hovered = -1;
    if (ItemHoverable(inner_bb, id)) {
        const float t =
            ImClamp((g.IO.MousePos.x - inner_bb.Min.x) / (inner_bb.Max.x - inner_bb.Min.x), 0.0f, 1.0f);
        const int v_idx = std::min((int)(t * item_count), item_count - 1);
        IM_ASSERT(v_idx >= 0 && v_idx < values_count);

        ImGui::BeginTooltip();
        const int idx0 = (v_idx + values_offset) % values_count;
        TextColored(ImColor(255, 255, 255, 255), "Level: %d", v_idx);

        for (int dataIdx = 0; dataIdx < num_hists; ++dataIdx) {
            const int v0 = pixel_counts[dataIdx * values_count + idx0];
            TextColored(ImColor(255, 255, 255, 255), "%s: %d", names[dataIdx], v0);
        }

        ImGui::EndTooltip();
        v_hovered = v_idx;
    }

    for (int data_idx = 0; data_idx < num_hists; ++data_idx) {
        const float t_step = 1.0f / (float)res_w;

        float v0 = pixel_counts[data_idx * values_count] / static_cast<float>(norm_pixel_count);
        float t0 = 0.0f;
        ImVec2 tp0 = ImVec2(t0, 1.0f - ImSaturate((v0 - scale_min) / (scale_max - scale_min)));

        const ImU32 col_base = colors[data_idx];
        const ImU32 col_hovered = InvertColorU32(colors[data_idx]);

        for (int n = 0; n < res_w; n++) {
            const float t1 = t0 + t_step;
            const int v1_idx = (int)(t0 * item_count + 0.5f);
            IM_ASSERT(v1_idx >= 0 && v1_idx < values_count);
            const float v1 =
                pixel_counts[data_idx * values_count + v1_idx] / static_cast<float>(norm_pixel_count);
            const ImVec2 tp1 = ImVec2(t1, 1.0f - ImSaturate((v1 - scale_min) / (scale_max - scale_min)));

            ImVec2 pos0 = ImLerp(inner_bb.Min, inner_bb.Max, tp0);
            ImVec2 pos1 = ImLerp(inner_bb.Min, inner_bb.Max, ImVec2(tp1.x, 1.0f));
            if (pos1.x >= pos0.x + 2.0f) {
                pos1.x -= 1.0f;
            }
            window->DrawList->AddRectFilled(pos0, pos1, v_hovered == v1_idx ? col_hovered : col_base);

            t0 = t1;
            tp0 = tp1;
        }
    }
}

} // namespace ImGui

namespace baktsiu {
namespace {
const char *const kInfoPopupName = "Info";

bool ToggleButton(const char *label, bool *value, const ImVec2 &size = ImVec2(0, 0), bool enable = true) {
    bool valueChanged = false;
    ImGuiContext &g = *ImGui::GetCurrentContext();

    if (*value) {
        ImGui::PushStyleColor(ImGuiCol_Button, g.Style.Colors[ImGuiCol_ButtonActive]);

        if (ImGui::Button(label, size)) {
            *value ^= true;
            valueChanged = true;
        }

        ImGui::PopStyleColor(1);
        return valueChanged;
    }

    if (!enable) {
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, g.Style.Colors[ImGuiCol_Button]);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, g.Style.Colors[ImGuiCol_Button]);
    }

    if (ImGui::Button(label, size) && enable) {
        *value = true;
        valueChanged = true;
    }

    if (!enable) {
        ImGui::PopStyleColor(2);
    }

    return valueChanged;
}

void renderInfoPopup(const char *name) {
    ImGui::SetNextWindowContentWidth(500.0f);
    if (ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        if (ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Escape))) {
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::BeginTabBar("ControlsBar", ImGuiTabBarFlags_None)) {
            if (ImGui::BeginTabItem("Controls")) {
                ImGui::Columns(2, nullptr, false);

                ImGui::Text("Show Info Panel");
                ImGui::Text("Toggle Property Window");
                ImGui::Text("Toggle Split View");
                ImGui::Text("Toggle Side-by-Side Column View");
                ImGui::Text("Toggle Pixel Warning Markers");
                ImGui::Text("Toggle Linear Image Filter");
                ImGui::NextColumn();

                ImGui::Text("F1");
                ImGui::Text("Tab");
                ImGui::Text("S");
                ImGui::Text("C");
                ImGui::Text("W");
                ImGui::Text("Q");
                ImGui::NextColumn();
                ImGui::Separator();

                ImGui::Text("Import Images");
                ImGui::Text("Export Session");
                ImGui::Text("Reload Selected Image");
                ImGui::Text("Close Selected Image");
                ImGui::Text("Close All Images");
                ImGui::NextColumn();

                ImGui::Text("Ctrl+O");
                ImGui::Text("Ctrl+E");
                ImGui::Text("F5");
                ImGui::Text("Backspace/Del");
                ImGui::Text("Ctrl+Shift+W");
                ImGui::NextColumn();

                ImGui::Separator();
                ImGui::Text("Pan");
                ImGui::Text("Offset Column View");
                ImGui::Text("Move compare split (Split / Column)");
                ImGui::Text("Zoom In/Out\n ");
                ImGui::Text("Zoom In/Out in Power-of-Two");
                ImGui::Text("Zoom to Actual Size");
                ImGui::Text("Fit to Viewport");
                ImGui::Text("Sync Column Views");
                ImGui::Text("Pixel Sniper");
                ImGui::NextColumn();

                ImGui::Text("Drag Middle Mouse Button");
                ImGui::Text("Drag Middle Mouse Button + Alt");
                ImGui::Text("Left click / drag on image");
                ImGui::Text("Mouse Scroll or\nDrag L+R Buttons Vertically\n(not in Split/Column compare)");
                ImGui::Text("+/-");
                ImGui::Text("/ or F");
                ImGui::Text("Shift+F");
                ImGui::Text("Alt+C");
                ImGui::Text("Holding Z");
                ImGui::NextColumn();

                ImGui::Separator();
                ImGui::Text("Next Compared Image");
                ImGui::Text("Previous Compared Image");
                ImGui::Text("Switch Compared Images");
                ImGui::NextColumn();

                ImGui::Text("D or Right Arrow");
                ImGui::Text("A or Left Arrow");
                ImGui::Text("X or Up Arrow");
#if defined(USE_VIDEO)
                ImGui::NextColumn();
                ImGui::Separator();
                ImGui::Text("Video: jump ±5 seconds");
                ImGui::NextColumn();
                ImGui::Text("Left / Right Arrow");
                ImGui::NextColumn();
                ImGui::Text("Video: frame step (, / .)");
                ImGui::NextColumn();
                ImGui::Text(",  .");
                ImGui::NextColumn();
                ImGui::Text("Video: next/prev in media list");
                ImGui::NextColumn();
                ImGui::Text("Ctrl+Shift+Left/Right\nor Ctrl+Shift+L/R, or A/D");
#endif

                ImGui::Columns(1);
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::Dummy(Vec2f(ImGui::GetFrameHeight()));

        if (ImGui::BeginTabBar("AboutBar", ImGuiTabBarFlags_None)) {
            if (ImGui::BeginTabItem("About")) {
                ImGui::TextWrapped("Bak-Tsiu %s, an image viewer designed for comparing images and examining "
                                   "pixel differences.",
                                   "1.0");

                ImGui::Text(u8"\nCopyright© Shih-Chin Weng. https://github.com/shihchinw/baktsiu");
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::EndPopup();
    }
}

} // namespace
void Viewer::toolbar() {
    ImGuiContext &g = *ImGui::GetCurrentContext();

    const bool compact = g.IO.DisplaySize.x < 940;
    top = compact ? 62.f : 32.f;
    ImGui::SetNextWindowPos(Vec2f(0.0f));
    ImGui::SetNextWindowSize(Vec2f(g.IO.DisplaySize.x, top));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, Vec2f(2.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, Vec2f(2.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, Vec2f(4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, Vec2f(0.5f, 0.75f)); // Make font icon align center.
    ImGui::PushStyleColor(ImGuiCol_Button, g.Style.Colors[ImGuiCol_MenuBarBg]);

    ImGui::Begin("toolbar", nullptr, ImGuiWindowFlags_NoDecoration);

    const Vec2f buttonSize(26.0f);
    const float toolbarTextBtnH = 26.0f;

    if (ImGui::Button(ICON_FA_INFO "##toolbarInfo", ImVec2(0.f, toolbarTextBtnH))) {
        ImGui::OpenPopup(kInfoPopupName);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Info");
    }

    ImGui::SameLine();
    if (ImGui::Button((std::string(ICON_FA_FILE_IMPORT) + " Import##toolbarImport").c_str(),
                      ImVec2(0.f, toolbarTextBtnH))) {
        dialog(false);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Import Images");
    }

    ImGui::SameLine();
    if (ImGui::Button((std::string(ICON_FA_FILE_EXPORT) + " Export##toolbarExport").c_str(),
                      ImVec2(0.f, toolbarTextBtnH))) {
        dialog(true);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Export Session");
    }

    const float comboMenuWidth =
        compact ? std::clamp((g.IO.DisplaySize.x - 430.f) * .5f, 55.f, 100.f) : 100.f;
    if (!compact)
        ImGui::SameLine(std::max(ImGui::GetItemRectMax().x + 4, (g.IO.DisplaySize.x - toolbarWidth) * 0.5f));
    float centeredToolBeginPos = g.CurrentWindow->DC.CursorPos.x;
    if (!(slots[0].video || slots[1].video)) {

        ToggleButton(ICON_FA_FEATHER, &display.smooth, buttonSize);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Smooth image");
        }
        ImGui::SameLine();
    }
    const bool couldCompare = library.paths.size() > 1;
    bool inSplitView = display.layout == Layout::Split;
    if (ToggleButton(ICON_FA_I_CURSOR, &inSplitView, buttonSize, couldCompare)) {
        setLayout(inSplitView ? Layout::Split : Layout::Single);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Split View");
    }

    ImGui::SameLine();
    bool inSideBySideView = display.layout == Layout::Columns;
    if (ToggleButton(ICON_FA_COLUMNS, &inSideBySideView, buttonSize, couldCompare)) {
        setLayout(inSideBySideView ? Layout::Columns : Layout::Single);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Side by Side View");
    }

    ImGui::SameLine();
    const bool canFlipMedia = !library.paths.empty();
    if (canFlipMedia) {
        auto drawFlipAxisButton = [&](const char *label, bool *leftState, bool *rightState,
                                      const char *tooltip) {
            const bool flipActive = *leftState || *rightState;
            if (flipActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, g.Style.Colors[ImGuiCol_ButtonActive]);
            }
            ImGui::Button(label, buttonSize);
            const bool flipLeft = ImGui::IsItemClicked(0);
            const bool flipRight = ImGui::IsItemClicked(1);
            if (flipActive) {
                ImGui::PopStyleColor(1);
            }
            if (flipLeft) {
                *leftState ^= true;
            }
            if (flipRight) {
                *rightState ^= true;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s\nLMB: left media\nRMB: right media", tooltip);
            }
        };

        drawFlipAxisButton(ICON_FA_ARROWS_ALT_V "##flipVert", &frames[0].flipY, &frames[1].flipY,
                           "Vertical flip");
        ImGui::SameLine();
        drawFlipAxisButton(ICON_FA_ARROWS_ALT_H "##flipHorz", &frames[0].flipX, &frames[1].flipX,
                           "Horizontal flip");
        ImGui::SameLine();
    } else {
        ImGui::SameLine();
    }

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, Vec2f(5.0f));
    ImGui::PushItemWidth(comboMenuWidth);
    const char *outTransformTypes[] = {"sRGB", "P3 D65", "BT.2020"};
    if (ImGui::BeginCombo("##OutputColorSpace", outTransformTypes[display.output])) {
        for (int i = 0; i < IM_ARRAYSIZE(outTransformTypes); i++) {
            bool isSelected = (display.output == i);
            if (ImGui::Selectable(outTransformTypes[i], isSelected)) {
                display.output = i;
            }

            if (isSelected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Display Color Primaries");
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(60.0f);
    float oldExposure = display.exposure;
    ImGui::SliderFloat("##EV", &display.exposure, -8.0f, 8.0f, "EV: %.1f");
    if (ImGui::IsItemClicked(1)) {
        display.exposure = 0.0f;
    }

    ImGui::SameLine();
    if (display.exposure != oldExposure)
        frames[0].dirty = frames[1].dirty = true;
    ImGui::SetNextItemWidth(80.0f);
    ImGui::SliderFloat("##Gamma", &display.gamma, 1.0f, 2.8f, "gamma: %.1f");
    if (ImGui::IsItemClicked(1)) {
        display.gamma = 2.2f;
    }

    ImGui::SameLine();
    const char *presentModes[] = {"RGB", "R", "G", "B", "Luminance", "CIE L*", "CIE a*", "CIE b*", "Alpha"};
    if (ImGui::BeginCombo("##Channel", presentModes[display.channel])) {
        for (int i = 0; i < IM_ARRAYSIZE(presentModes); i++) {
            bool isSelected = (display.channel == i);
            if (ImGui::Selectable(presentModes[i], isSelected)) {
                display.channel = i;
            }

            if (isSelected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Channels");
    }

    ImGui::PopItemWidth();
    ImGui::PopStyleVar(1);

    ImGui::SameLine();
    ToggleButton(ICON_FA_FILM, &display.tone, buttonSize, display.channel == 0);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("ACES tone mapping (only when Channels is RGB)");
    }

    ImGui::SameLine();
    ToggleButton(ICON_FA_EXCLAMATION_TRIANGLE, &display.markers, buttonSize);
    if (ImGui::IsItemClicked(1)) {
        ImGui::OpenPopup("PixelMarkMenu");
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Pixel Warning Markers");
    }

    if (ImGui::BeginPopup("PixelMarkMenu")) {
        const bool enableCompareView = display.layout != Layout::Single;

        for (int mode : {1, 2}) {
            if (ImGui::MenuItem(mode == 1 ? "Difference" : "Diff as Heatmap", nullptr,
                                display.difference == mode, enableCompareView))
                display.difference = display.difference == mode ? 0 : mode;
        }
        const bool clipping = !enableCompareView || display.difference == 0;
        ImGui::MenuItem("Overflow", nullptr, &display.highlights, clipping);
        ImGui::MenuItem("Underflow", nullptr, &display.shadows, clipping);
        ImGui::EndPopup();
    }

    ImGui::SameLine();
    ToggleButton(ICON_FA_TH "##WrapAround", &display.tile, buttonSize);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Wrap Around / Tile Mode");
    }

    ImGui::SameLine();
    toolbarWidth = g.CurrentWindow->DC.CursorPos.x - centeredToolBeginPos;

    // Show buttons at right hand side.
    ImGui::SameLine(g.IO.DisplaySize.x - (buttonSize.x + g.Style.ItemSpacing.x) * 2.0f);
    if (compact)
        ImGui::SetCursorPosY(2);
    ToggleButton(ICON_FA_COMMENT_ALT, &display.names, buttonSize);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Image Name Tags");
    }

    ImGui::SameLine(g.IO.DisplaySize.x - buttonSize.x - g.Style.ItemSpacing.x);
    ToggleButton(ICON_FA_CHART_BAR, &inspector, buttonSize);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Property Window");
    }

    ImGui::PopStyleColor(1);
    ImGui::PopStyleVar(7);

    if (help) {
        ImGui::OpenPopup(kInfoPopupName);
        help = false;
    }
    renderInfoPopup(kInfoPopupName);
    if (confirmRemove || confirmClear) {
        ImGui::OpenPopup(confirmRemove ? "Close Selected Image" : "Close All Images");
        confirmRemove = confirmClear = false;
    }
    for (bool all : {false, true}) {
        if (ImGui::BeginPopupModal(all ? "Close All Images" : "Close Selected Image", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            if (all)
                ImGui::TextUnformatted("Close all images?");
            else if (library.selected[0] >= 0)
                ImGui::TextWrapped("Close image %s?", library.paths[library.selected[0]].c_str());
            ImGui::Separator();
            if (ImGui::Button("OK", {125, 0})) {
                if (all)
                    clear();
                else
                    remove();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SetItemDefaultFocus();
            ImGui::SameLine();
            if (ImGui::Button("Cancel", {125, 0}) || ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Escape)))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    ImGui::End();
}

void Viewer::properties() {
    bool video = slots[0].video || slots[1].video;
    const float height = ImGui::GetContentRegionAvail().y;
    ImGui::BeginChild("details", {0, height * propSplit});
    if (ImGui::CollapsingHeader("Histogram") && renderer.supportsHistogram()) {
        for (int i : {0, 1}) {
            if (!frames[i].texture)
                continue;
            if (frames[1].texture)
                ImGui::TextUnformatted(i ? "Right" : "Left");
            auto counts = renderer.histograms[i];
            std::nth_element(counts.begin(), counts.end() - 25, counts.end());
            static const ImColor colors[] = {ImColor(255, 0, 0, 150), ImColor(0, 255, 0, 150),
                                             ImColor(0, 0, 255, 150)};
            const char *names[] = {"R", "G", "B"};
            ImGui::PlotMultiHistograms(i ? "##histR" : "##histL", 3, names, colors,
                                       renderer.histograms[i].data(), std::max(1, counts[counts.size() - 25]),
                                       256, 0, 1, {ImGui::GetContentRegionAvail().x, 100});
        }
    }
    if (ImGui::CollapsingHeader(video ? "Video Properties" : "Image Properties",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        for (int i : {0, 1}) {
            if (!frames[i].texture || (i && !video))
                continue;
            auto &f = frames[i];
            ImGui::PushID(i);
            if (video && frames[1].texture)
                ImGui::TextUnformatted(i ? "Right" : "Left");
            ImGui::Columns(2, nullptr, false);
            ImGui::SetColumnWidth(0, 100);
            auto field = [](const char *name) {
                ImGui::TextUnformatted(name);
                ImGui::NextColumn();
            };
            field(video ? "Property" : "Attribute");
            field("Value");
            ImGui::Separator();
            auto profile = [&](const char *name, int &value, const auto &labels) {
                field(name);
                ImGui::TextUnformatted(labels[value]);
                if (ImGui::BeginPopupContextItem(name)) {
                    for (int k = 0; k < int(std::size(labels)); ++k)
                        if (ImGui::Selectable(labels[k], value == k)) {
                            value = k;
                            f.dirty = true;
                            inputProfiles[slots[i].path] = {f.encoding, f.primaries};
                        }
                    ImGui::EndPopup();
                }
                ImGui::NextColumn();
            };
            const char *primaries[] = {"BT.709", "P3 D65", "BT.2020", "ACES AP0", "ACES AP1"};
            const char *encodings[] = {"Linear", "BT.2020", "HLG", "PQ", "BT.709", "sRGB"};
            profile("Color Primaries", f.primaries, primaries);
            profile("Color Encoding", f.encoding, encodings);
            field(video ? "File" : "Location");
            ImGui::TextUnformatted(slots[i].path.c_str());
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", slots[i].path.c_str());
            ImGui::NextColumn();
            field("Resolution");
            ImGui::Text("%dx%d", f.pixels.x, f.pixels.y);
            ImGui::NextColumn();
            if (slots[i].video) {
                field("Duration");
                ImGui::Text("%.3f s", slots[i].video->durationSec());
                ImGui::NextColumn();
                field("Position");
                ImGui::Text("%.3f s", std::clamp(time - slots[i].start, 0., slots[i].video->durationSec()));
                ImGui::NextColumn();
                field("Frame rate");
                ImGui::Text("%.2f fps", 1. / slots[i].video->frameDurationSec());
                ImGui::NextColumn();
            }
            ImGui::Columns(1);
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::InvisibleButton("##resize", {ImGui::GetContentRegionAvail().x, 4});
    if (ImGui::IsItemHovered() || ImGui::IsItemActive())
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    if (ImGui::IsItemActive())
        propSplit = std::clamp(propSplit + ImGui::GetIO().MouseDelta.y / height, .15f, .8f);
    ImGui::Text("  " ICON_FA_LAYER_GROUP "  %s", video ? "Media" : "Images");
    ImGui::BeginChild("files", {0, -ImGui::GetFrameHeightWithSpacing()}, true);
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {0, .5f});
    ImGuiListClipper clip(int(library.paths.size()));
    while (clip.Step())
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            ImGui::PushID(i);
            const char *side = library.selected[0] == i ? "L" : library.selected[1] == i ? "R" : " ";
            const auto label = (video ? std::string(side) + "   " : "          ") +
                               std::filesystem::u8path(library.paths[i]).filename().u8string();
            const auto pos = ImGui::GetCursorScreenPos();
            if (video) {
                auto tint = library.selected[0] == i ? ImVec4(.25f, .80f, .75f, 1)
                            : library.selected[1] == i && display.layout != Layout::Single
                                ? ImVec4(.95f, .55f, .20f, 1)
                                : ImGui::GetStyleColorVec4(ImGuiCol_Text);
                ImGui::PushStyleColor(ImGuiCol_Text, tint);
            }
            if (ImGui::Selectable(label.c_str(),
                                  library.selected[0] == i && (!video || display.layout == Layout::Single), 0,
                                  {0, 24}))
                library.select(0, i);
            if (video)
                ImGui::PopStyleColor();
            if (ImGui::IsItemClicked(1)) {
                library.select(1, i);
                if (video && display.layout == Layout::Single)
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
            if (!video) {
                int active = library.selected[0] == i ? 0 : library.selected[1] == i ? 1 : -1;
                GLuint preview = thumbnail(library.paths[i]);
                if (preview) {
                    auto *draw = ImGui::GetWindowDrawList();
                    draw->AddImage((ImTextureID)(intptr_t)preview, pos, {pos.x + 28, pos.y + 22});
                    draw->AddRect(pos, {pos.x + 28, pos.y + 22},
                                  active == 0 ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 128));
                    if (active >= 0 && display.layout != Layout::Single)
                        draw->AddText({pos.x + ImGui::GetWindowContentRegionWidth() - 16, pos.y + 4},
                                      IM_COL32_WHITE, active ? ICON_FA_ANGLE_RIGHT : ICON_FA_ANGLE_LEFT);
                }
            }
            ImGui::PopID();
        }
    ImGui::PopStyleVar();
    ImGui::EndChild();

    auto button = [](const char *label, const char *tip) {
        bool clicked = ImGui::SmallButton(label);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tip);
        return clicked;
    };
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - 145.f));
    if (button(ICON_FA_FILE_IMPORT " Import", "Import Images"))
        dialog(false);
    ImGui::SameLine();
    if (button(ICON_FA_SYNC_ALT, "Reload Selected Image") && library.selected[0] >= 0)
        refresh(0);
    ImGui::SameLine();
    if (button(ICON_FA_MINUS_CIRCLE, "Close Selected Image") && library.selected[0] >= 0) {
        if (ImGui::GetIO().KeyShift)
            remove();
        else
            confirmRemove = true;
    }
    ImGui::SameLine();
    if (button(ICON_FA_TRASH_ALT, "Close All Images") && !library.paths.empty()) {
        if (ImGui::GetIO().KeyShift)
            clear();
        else
            confirmClear = true;
    }
}
} // namespace baktsiu
