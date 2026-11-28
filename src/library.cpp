#include "library.h"
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <windows.h>

namespace baktsiu {
void Library::append(const std::vector<std::string> &files) {
    for (const auto &path : files) {
        paths.push_back(path);
        if (selected[0] < 0)
            selected[0] = 0;
        else if (selected[1] < 0)
            selected[1] = int(paths.size()) - 1;
    }
}

void Library::select(int side, int index) {
    if (index < 0 || index >= int(paths.size()))
        return;
    if (selected[1 - side] == index)
        std::swap(selected[0], selected[1]);
    selected[side] = index;
    if (selected[0] < 0)
        std::swap(selected[0], selected[1]);
}

void Library::cycle(int side, int direction) {
    const int size = int(paths.size());
    if (size <= 1)
        return;
    int next = (selected[side] + direction + size) % size;
    selected[side] = next;
    if (next == selected[1 - side])
        selected[1 - side] = (next + direction + size) % size;
}

void Library::erase(int index) {
    if (index < 0 || index >= int(paths.size()))
        return;
    paths.erase(paths.begin() + index);
    for (int &i : selected) {
        if (i == index)
            i = -1;
        else if (i > index)
            --i;
    }
    for (int side : {0, 1}) {
        if (selected[side] >= 0)
            continue;
        for (int i = 0; i < int(paths.size()); ++i) {
            if (i != selected[1 - side]) {
                selected[side] = i;
                break;
            }
        }
    }
    if (selected[0] < 0)
        std::swap(selected[0], selected[1]);
}

void Library::move(int from, int to) {
    if (from == to || std::min(from, to) < 0 || std::max(from, to) >= int(paths.size()))
        return;
    auto path = std::move(paths[from]);
    paths.erase(paths.begin() + from);
    paths.insert(paths.begin() + to, std::move(path));
    for (int &i : selected) {
        if (i == from)
            i = to;
        else if (from < i && i <= to)
            --i;
        else if (to <= i && i < from)
            ++i;
    }
}

std::vector<std::string> readSession(const std::filesystem::path &file) {
    std::ifstream input(file, std::ios::binary);
    nlohmann::json doc;
    input >> doc;
    if (doc.at("asset").at("generator") != "baktsiu")
        throw std::runtime_error("This file is not a Bak-Tsiu session.");
    std::vector<std::string> files;
    if (!doc.count("images"))
        return files;
    if (!doc.at("images").is_array())
        throw std::runtime_error("Invalid session image list.");
    for (const auto &item : doc.at("images")) {
        auto path = std::filesystem::u8path(item.at("uri").get<std::string>());
        files.push_back((file.parent_path() / path).lexically_normal().u8string());
    }
    return files;
}

void writeSession(const std::filesystem::path &file, const Library &items) {
    nlohmann::json images = nlohmann::json::array();
    for (const auto &path : items.paths)
        images.push_back(
            {{"uri", std::filesystem::absolute(std::filesystem::u8path(path)).generic_u8string()}});
    nlohmann::json doc = {{"asset", {{"version", "2.0"}, {"generator", "baktsiu"}}}, {"images", images}};
    auto temp = file;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    try {
        std::ofstream output;
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output.open(temp, std::ios::binary);
        output << doc.dump(2);
        output.close();
        if (!MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Could not replace the session file.");
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        throw;
    }
}
} // namespace baktsiu
