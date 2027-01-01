#pragma once

#include <cstddef>
#include <cstdint>

#include "dream/render/video_options.h"

namespace dream::render::gl {

// The finished picture through one of RetroArch's shaders, by librashader: a library beside the
// program, looked for when a shader is first chosen. For the thread that owns the context.
class ScreenFilter {
public:
    static bool available();  // the library and its shaders are there

    void choose(VideoFilter filter);
    VideoFilter chosen() const { return wanted_; }
    // Makes the one chosen, once nobody has turned further for a moment: it takes up to a second.
    bool ready();
    // Between two textures of one RGBA8 level, both with their first row at the top.
    bool draw(unsigned from, std::uint32_t width, std::uint32_t height, unsigned to,
              std::uint32_t to_width, std::uint32_t to_height);
    bool take_failure();  // once, when the one chosen cannot be made or drawn

private:
    bool make();
    bool fail();

    void* chain_ =
        nullptr;  // libra_gl_filter_chain_t; what it holds in OpenGL ends with the context
    VideoFilter wanted_ = VideoFilter::Original, made_ = VideoFilter::Original;
    std::uint64_t since_ = 0;
    std::size_t frame_ = 0;
    bool failed_ = false;
};

}  // namespace dream::render::gl
