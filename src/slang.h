#pragma once

#include <memory>
#include <string>
#include <vector>

struct SlangParam {
    std::string name, description; // UTF-8
    float initial, min, max, step, value;
};

// Call load, render and reset on the same current WGL context (OpenGL 3.3+).
// Reset before deleting that context. The caller presents with SwapBuffers.
class Slang {
public:
    Slang();
    ~Slang();
    Slang(const Slang&) = delete;
    Slang& operator=(const Slang&) = delete;
    bool load(const std::wstring& file, std::wstring& error);
    void reset();
    // Update only value. Changed values take effect at the next render.
    std::vector<SlangParam>& params() { return controls; }
    // Input is a GL_RGBA8 texture with row 0 at the top of the game image.
    // Destination is a GL framebuffer (0 for window), rectangle from bottom left.
    bool render(unsigned sourceTexture, unsigned width, unsigned height,
                unsigned framebuffer, unsigned viewportX, unsigned viewportY,
                unsigned viewportWidth, unsigned viewportHeight, std::wstring& error);

private:
    struct Impl;
    std::unique_ptr<Impl> active;
    std::vector<SlangParam> controls;
};
