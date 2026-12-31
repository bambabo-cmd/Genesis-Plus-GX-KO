#include "slang.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#define LIBRA_RUNTIME_OPENGL
#include "librashader.h"

namespace {
std::string utf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w.data(), int(w.size()),
                                nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    if (n) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w.data(), int(w.size()),
                                s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring wide(const char* s) {
    if (!s) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (!n) return {};
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n);
    w.pop_back();
    return w;
}

// ABI 2 calls the loader using WINAPI on x86. The exported C functions use cdecl.
const void* WINAPI glProc(const char* name) {
    PROC ptr = wglGetProcAddress(name);
    auto addr = reinterpret_cast<INT_PTR>(ptr);
    if ((addr >= 0 && addr <= 3) || addr == -1)
        ptr = GetProcAddress(GetModuleHandleW(L"opengl32.dll"), name);
    return reinterpret_cast<const void*>(ptr);
}

HMODULE openLibrary() {
    std::wstring path(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
    if (!n || n >= path.size()) return nullptr;
    path.resize(n);
    const auto last = path.find_last_of(L"\\/");
    if (last == std::wstring::npos) return nullptr;
    path.resize(last + 1);
    path += L"librashader.dll";
    return LoadLibraryW(path.c_str());
}

struct Api {
#define LIBRA_PROCS(X) \
    X(instance_abi_version) X(instance_api_version) \
    X(error_free) X(error_write) X(error_free_string) \
    X(preset_create_with_options) X(preset_free) \
    X(preset_ctx_create) X(preset_ctx_set_runtime) X(preset_ctx_free) \
    X(preset_get_runtime_params) X(preset_free_runtime_params) \
    X(gl_filter_chain_create) X(gl_filter_chain_free) X(gl_filter_chain_frame) \
    X(gl_filter_chain_set_param) X(gl_filter_chain_get_param)
#define DECLARE_LIBRA(f) PFN_libra_##f f = nullptr;
    LIBRA_PROCS(DECLARE_LIBRA)
#undef DECLARE_LIBRA
    size_t version = 0;
    bool init(std::wstring& error) {
        // Keep a single reference through process exit. The Rust runtime can
        // keep global worker threads alive after a filter chain is released.
        static HMODULE module = openLibrary();
        if (!module) {
            error = L"실행 파일 옆의 32비트 librashader.dll을 불러올 수 없습니다.";
            return false;
        }
#define LOAD_LIBRA(f) do { \
        FARPROC p = GetProcAddress(module, "libra_" #f); \
        if (!p) { error = L"librashader.dll에 필요한 함수가 없습니다. " + wide("libra_" #f); return false; } \
        std::memcpy(&f, &p, sizeof(f)); \
    } while (0);
        LIBRA_PROCS(LOAD_LIBRA)
#undef LOAD_LIBRA
#undef LIBRA_PROCS
        if (instance_abi_version() != LIBRASHADER_CURRENT_ABI) {
            error = L"librashader ABI 2가 필요합니다.";
            return false;
        }
        version = std::min<size_t>(instance_api_version(), LIBRASHADER_CURRENT_VERSION);
        return true;
    }
    void discard(libra_error_t e) { if (e) error_free(&e); }
    bool check(libra_error_t e, std::wstring& error) {
        if (!e) return true;
        char* text = nullptr;
        error_write(e, &text);
        error = L"Slang 처리 오류\n" + wide(text);
        if (text) error_free_string(&text);
        error_free(&e);
        return false;
    }
};

// Plain shaders need a one-pass preset. Use an absolute shader path for
// relative includes. Do not require write access to the shader collection.
struct PresetFile {
    std::string filename;
    std::wstring temporary;
    ~PresetFile() { if (!temporary.empty()) DeleteFileW(temporary.c_str()); }
    bool prepare(const std::wstring& file, std::wstring& error) {
        std::wstring full(32768, L'\0');
        DWORD n = GetFullPathNameW(file.c_str(), DWORD(full.size()), full.data(), nullptr);
        if (!n || n >= full.size()) {
            error = L"셰이더 경로가 올바르지 않습니다.";
            return false;
        }
        full.resize(n);
        auto dot = full.find_last_of(L'.');
        const wchar_t* ext = dot == std::wstring::npos ? L"" : full.c_str() + dot;
        filename = utf8(full);
        if (filename.empty() || full.find_first_of(L"\"\r\n") != std::wstring::npos) {
            error = L"셰이더 파일 이름을 읽을 수 없습니다.";
            return false;
        }
        if (!_wcsicmp(ext, L".slangp")) return true;
        if (_wcsicmp(ext, L".slang")) {
            error = L".slangp 또는 .slang 파일을 선택하세요.";
            return false;
        }
        std::replace(filename.begin(), filename.end(), '\\', '/');
        const std::string contents = "shaders = 1\nshader0 = \"" + filename + "\"\n";
        error = L"단일 셰이더용 임시 프리셋을 만들 수 없습니다.";
        std::wstring folder(32768, L'\0');
        n = GetTempPathW(DWORD(folder.size()), folder.data());
        if (!n || n >= folder.size()) return false;
        folder.resize(n);
        folder += L"GxKO_" + std::to_wstring(GetCurrentProcessId()) + L"_";
        for (unsigned i = 0; i < 32; ++i) {
            auto path = folder + std::to_wstring(GetTickCount() + i) + L".slangp";
            HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
            if (f == INVALID_HANDLE_VALUE) {
                if (GetLastError() == ERROR_FILE_EXISTS) continue;
                return false;
            }
            temporary = path;
            DWORD bytes = 0;
            BOOL ok = WriteFile(f, contents.data(), DWORD(contents.size()), &bytes, nullptr);
            CloseHandle(f);
            if (!ok || bytes != contents.size()) return false;
            filename = utf8(path);
            if (filename.empty()) return false;
            error.clear();
            return true;
        }
        return false;
    }
};
} // namespace

struct Slang::Impl {
    Api api;
    HGLRC context = nullptr;
    libra_gl_filter_chain_t chain = nullptr;
    std::vector<float> current;
    size_t frame = 0;
    GLuint tex = 0, fbo = 0;
    unsigned outW = 0, outH = 0;
    PFNGLGENFRAMEBUFFERSPROC genFbo = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC deleteFbo = nullptr;
    PFNGLBINDFRAMEBUFFERPROC bind = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC attach = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC status = nullptr;
    PFNGLBLITFRAMEBUFFERPROC blit = nullptr;
    PFNGLACTIVETEXTUREPROC unit = nullptr;
    PFNGLBINDSAMPLERPROC sampler = nullptr;

    ~Impl() {
        if (!context || context != wglGetCurrentContext()) return;
        if (chain) api.discard(api.gl_filter_chain_free(&chain));
        if (fbo) deleteFbo(1, &fbo);
        if (tex) glDeleteTextures(1, &tex);
    }
    bool init(std::wstring& error) {
        context = wglGetCurrentContext();
        GLint major = 0, minor = 0;
        if (context) {
            glGetIntegerv(GL_MAJOR_VERSION, &major);
            glGetIntegerv(GL_MINOR_VERSION, &minor);
        }
        error = L"Slang 셰이더에는 OpenGL 3.3 이상이 필요합니다.";
        if (major < 3 || (major == 3 && minor < 3)) return false;
#define LOAD_GL(field, name) \
        field = reinterpret_cast<decltype(field)>(glProc(#name)); \
        if (!field) return false
        LOAD_GL(genFbo, glGenFramebuffers);
        LOAD_GL(deleteFbo, glDeleteFramebuffers);
        LOAD_GL(bind, glBindFramebuffer);
        LOAD_GL(attach, glFramebufferTexture2D);
        LOAD_GL(status, glCheckFramebufferStatus);
        LOAD_GL(blit, glBlitFramebuffer);
        LOAD_GL(unit, glActiveTexture);
        LOAD_GL(sampler, glBindSampler);
#undef LOAD_GL
        error.clear();
        return api.init(error);
    }
    bool build(const std::string& filename, std::vector<SlangParam>& controls,
               std::wstring& error) {
        libra_preset_ctx_t ctx = nullptr;
        if (!api.check(api.preset_ctx_create(&ctx), error)) return false;
        if (!api.check(api.preset_ctx_set_runtime(&ctx, LIBRA_PRESET_CTX_RUNTIME_GL_CORE), error)) {
            api.discard(api.preset_ctx_free(&ctx));
            return false;
        }
        libra_preset_opt_t opts{};
        opts.version = api.version;
        opts.original_aspect_uniforms = true;
        libra_shader_preset_t preset = nullptr;
        // Creating a preset consumes ctx. Creating a chain consumes preset.
        if (!api.check(api.preset_create_with_options(filename.c_str(), &ctx, &opts, &preset), error))
            return false;
        libra_preset_param_list_t list{};
        if (!api.check(api.preset_get_runtime_params(&preset, &list), error)) {
            api.discard(api.preset_free(&preset));
            return false;
        }
        for (uint64_t i = 0; i < list.length; ++i) {
            const auto& p = list.parameters[i];
            if (!p.name || !*p.name || !(p.minimum <= p.maximum)) continue;
            controls.push_back({p.name, p.description && *p.description ? p.description : p.name,
                                p.initial, p.minimum, p.maximum, p.step, p.initial});
        }
        api.discard(api.preset_free_runtime_params(list));
        filter_chain_gl_opt_t config{};
        config.version = api.version;
        config.glsl_version = 0; // use GL context's GLSL version
        config.disable_cache = true;
        if (!api.check(api.gl_filter_chain_create(&preset, glProc, &config, &chain), error))
            return false;
        // A preset may override the defaults declared in #pragma parameter.
        for (auto& p : controls) {
            float v = p.initial;
            api.discard(api.gl_filter_chain_get_param(&chain, p.name.c_str(), &v));
            current.push_back(p.value = v);
        }
        return true;
    }
    bool resize(unsigned w, unsigned h, std::wstring& error) {
        if (w == outW && h == outH) return true;
        outW = outH = 0;
        if (!fbo) genFbo(1, &fbo);
        if (!tex) glGenTextures(1, &tex);
        if (!fbo || !tex) {
            error = L"Slang 출력 버퍼를 만들 수 없습니다.";
            return false;
        }
        unit(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
        bind(GL_FRAMEBUFFER, fbo);
        attach(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        bool ok = status(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        bind(GL_FRAMEBUFFER, 0);
        if (!ok) {
            error = L"Slang 출력 텍스처를 연결할 수 없습니다.";
            return false;
        }
        outW = w;
        outH = h;
        return true;
    }
};

Slang::Slang() = default;
Slang::~Slang() = default;

void Slang::reset() {
    active.reset();
    controls.clear();
}
bool Slang::load(const std::wstring& file, std::wstring& error) {
    error.clear();
    auto next = std::make_unique<Impl>();
    std::vector<SlangParam> params;
    PresetFile preset;
    if (!next->init(error) || !preset.prepare(file, error) ||
        !next->build(preset.filename, params, error)) return false;
    active.swap(next);
    controls.swap(params);
    return true;
}
bool Slang::render(unsigned source, unsigned width, unsigned height,
                   unsigned framebuffer, unsigned x, unsigned y,
                   unsigned w, unsigned h, std::wstring& error) {
    error.clear();
    if (!active || !source || wglGetCurrentContext() != active->context ||
        controls.size() != active->current.size()) {
        error = L"Slang 렌더링 상태가 올바르지 않습니다.";
        return false;
    }
    if (!w || !h || !width || !height) return true;
    auto& gl = *active;
    if (!gl.resize(w, h, error)) return false;
    for (size_t i = 0; i < controls.size(); ++i) {
        auto& p = controls[i];
        if (gl.current[i] == p.value) continue;
        p.value = std::isfinite(p.value) ? std::clamp(p.value, p.min, p.max) : gl.current[i];
        if (!gl.api.check(gl.api.gl_filter_chain_set_param(&gl.chain, p.name.c_str(), p.value), error))
            return false;
        gl.current[i] = p.value;
    }
    frame_gl_opt_t opt{};
    opt.version = gl.api.version;
    opt.frame_direction = 1;
    opt.total_subframes = opt.current_subframe = 1;
    opt.aspect_ratio = float(w) / float(h);
    opt.brightness_nits = 200.f;
    opt.clear_history = gl.frame == 0;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FRAMEBUFFER_SRGB);
    // ABI 2 accepts two *texture* handles. The window framebuffer cannot be
    // passed as the output texture, so copy via a persistent read framebuffer.
    auto result = gl.api.gl_filter_chain_frame(&gl.chain, gl.frame,
        {source, GL_RGBA8, width, height}, {gl.tex, GL_RGBA8, w, h}, nullptr, nullptr, &opt);
    gl.unit(GL_TEXTURE0);
    gl.sampler(0, 0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    gl.bind(GL_FRAMEBUFFER, framebuffer);
    if (!gl.api.check(result, error)) return false;
    gl.bind(GL_READ_FRAMEBUFFER, gl.fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    gl.blit(0, h, w, 0, x, y, x + w, y + h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.bind(GL_READ_FRAMEBUFFER, framebuffer);
    ++gl.frame;
    return true;
}
