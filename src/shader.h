#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace Shader {
struct Param {
    std::string id, label; // UTF-8
    float value, min, max, step;
};
bool init(HWND);
bool load(const std::wstring& file, std::string& error);
std::vector<Param>& params();
void render(const uint16_t* pixels, int w, int h, int vw, int vh, bool gg);
void close();
}
