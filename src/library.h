#pragma once
#include <array>
#include <deque>
#include <filesystem>
#include <string>
#include <vector>

namespace baktsiu {
struct Library {
    std::vector<std::string> paths;
    std::array<int, 2> selected{-1, -1};
    void append(const std::vector<std::string> &files);
    void erase(int index);
    void move(int from, int to);
    void cycle(int side, int direction);
    void select(int side, int index);
};

std::vector<std::string> readSession(const std::filesystem::path &file);
void writeSession(const std::filesystem::path &file, const Library &items);
} // namespace baktsiu
