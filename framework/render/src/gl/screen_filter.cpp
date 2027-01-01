#include "dream/render/gl/screen_filter.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <type_traits>
#include <utility>

#include "dream/log.h"

#include <SDL3/SDL.h>
#define LIBRA_RUNTIME_OPENGL
#include "librashader.h"

namespace dream::render::gl {
namespace {

#if defined(_WIN32)
constexpr const char* kFile = "librashader.dll";
#elif defined(__APPLE__)
constexpr const char* kFile = "librashader.dylib";
#else
constexpr const char* kFile = "librashader.so";
#endif

struct Library {
    PFN_libra_instance_abi_version abi = nullptr;
    PFN_libra_preset_create preset = nullptr;
    PFN_libra_gl_filter_chain_create create = nullptr;
    PFN_libra_gl_filter_chain_frame frame = nullptr;
    PFN_libra_gl_filter_chain_free free = nullptr;
    PFN_libra_error_write error_write = nullptr;
    PFN_libra_error_free_string error_free_string = nullptr;
    PFN_libra_error_free error_free = nullptr;
    bool good = false;
};

std::filesystem::path beside(const char* name) {
    const char* base = SDL_GetBasePath();
    return std::filesystem::path(reinterpret_cast<const char8_t*>(base ? base : "")) / name;
}

std::string text_of(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

bool complain(const char* what) {
    DREAM_LOG_WARN(Video, "Screen filter: %s", what);
    std::fprintf(stderr, "screen filter: %s\n", what);
    return false;
}

// Opened once and kept until the program ends.
const Library& library() {
    static const Library opened = [] {
        Library l;
        auto* file = SDL_LoadObject(text_of(beside(kFile)).c_str());
        if (!file) {
            complain(SDL_GetError());
            return l;
        }
        bool all = true;
        const auto take = [&](auto& to, const char* name) {
            to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(
                SDL_LoadFunction(file, name));
            all &= to != nullptr;
        };
        take(l.abi, "libra_instance_abi_version");
        take(l.preset, "libra_preset_create");
        take(l.create, "libra_gl_filter_chain_create");
        take(l.frame, "libra_gl_filter_chain_frame");
        take(l.free, "libra_gl_filter_chain_free");
        take(l.error_write, "libra_error_write");
        take(l.error_free_string, "libra_error_free_string");
        take(l.error_free, "libra_error_free");
        l.good = all && l.abi() == LIBRASHADER_CURRENT_ABI;
        if (!l.good)
            complain("this librashader is another version, or has no OpenGL in it");
        return l;
    }();
    return opened;
}

bool good(libra_error_t error) {
    if (!error)
        return true;
    const auto& l = library();
    char* text = nullptr;
    complain(l.error_write(error, &text) == 0 && text ? text : "unknown error");
    if (text)
        l.error_free_string(&text);
    l.error_free(&error);
    return false;
}

libra_gl_filter_chain_t* chain_of(void*& chain) {
    return reinterpret_cast<libra_gl_filter_chain_t*>(&chain);
}

const void* gl_function(const char* name) {
    return reinterpret_cast<const void*>(SDL_GL_GetProcAddress(name));
}

}  // namespace

}  // namespace dream::render::gl

bool dream::render::screen_filters_available() {
    return gl::ScreenFilter::available();
}

namespace dream::render::gl {

bool ScreenFilter::available() {
    static const bool there = [] {
        std::error_code error;
        return std::filesystem::exists(beside(kFile), error) &&
               std::filesystem::exists(beside("shaders"), error);
    }();
    return there;
}

void ScreenFilter::choose(VideoFilter filter) {
    if (!filter_preset(filter))
        filter = VideoFilter::Original;
    if (filter == wanted_)
        return;
    wanted_ = filter;
    since_ = SDL_GetTicks();
}

bool ScreenFilter::fail() {
    made_ = wanted_ = VideoFilter::Original;
    failed_ = true;
    return false;
}

bool ScreenFilter::make() {
    const auto& l = library();
    if (chain_)
        good(l.free(chain_of(chain_)));
    chain_ = nullptr;
    frame_ = 0;
    made_ = VideoFilter::Original;
    if (!l.good)
        return fail();
    const auto began = SDL_GetTicks();
    libra_shader_preset_t preset = nullptr;
    filter_chain_gl_opt_t options{};
    options.version = LIBRASHADER_CURRENT_VERSION;
    options.glsl_version = 330;
    const char* name = filter_preset(wanted_);
    if (!good(l.preset(text_of(beside("shaders") / name).c_str(), &preset)) ||
        !good(l.create(&preset, gl_function, &options, chain_of(chain_))))
        return fail();
    made_ = wanted_;
    DREAM_LOG_INFO(Video, "Screen filter %s made in %llu ms", name,
                   static_cast<unsigned long long>(SDL_GetTicks() - began));
    return true;
}

bool ScreenFilter::ready() {
    if (wanted_ == VideoFilter::Original)
        return false;
    if (wanted_ == made_)
        return true;
    // Test runs count their pictures, so theirs do not depend on the clock.
    static const bool at_once = std::getenv("DREAM_HIDDEN") != nullptr;
    return (at_once || SDL_GetTicks() - since_ >= 400) && make();
}

bool ScreenFilter::draw(unsigned from, std::uint32_t width, std::uint32_t height, unsigned to,
                        std::uint32_t to_width, std::uint32_t to_height) {
    constexpr unsigned kRgba8 = 0x8058;
    const libra_image_gl_t picture{from, kRgba8, width, height},
        out{to, kRgba8, to_width, to_height};
    const libra_viewport_t viewport{0, 0, to_width, to_height};
    frame_gl_opt_t options{};
    options.version = LIBRASHADER_CURRENT_VERSION;
    options.frame_direction = 1;
    options.total_subframes = options.current_subframe = 1;
    options.frames_per_second = 60;
    options.frametime_delta = 17;
    options.brightness_nits = 200;
    options.aspect_ratio = static_cast<float>(to_width) / static_cast<float>(to_height);
    return good(library().frame(chain_of(chain_), frame_++, picture, out, &viewport, nullptr,
                                &options)) ||
           fail();
}

bool ScreenFilter::take_failure() {
    return std::exchange(failed_, false);
}

}  // namespace dream::render::gl
