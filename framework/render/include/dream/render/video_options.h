#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace dream::render {

// Filters for the whole picture: their library and shaders are there. Asked again each time.
bool screen_filters_available();

enum class VideoFilter {
    Original,
    // On each sprite, before it is drawn.
    ScaleNxPlus,
    SpriteXbrzAuto,
    LinearSoftening,
    // On the finished picture: RetroArch's shaders.
    CrtGeom,
    CrtLottes,
    CrtRoyale,
    CrtGuest,
    CrtLight,
    CrtDosClean,
    CrtDosDirty,
    CrtDosScanlines,
    Scanlines,
    ScanlinesStrong,
    ScanlinesOssc,
    ScanlinesDark,
    XbrzScreen,
    ScaleFx
};

struct VideoFilterOption {
    VideoFilter mode;
    std::string_view key;          // in the settings file
    const char* label;             // on screen, or its key in the table of translations
    const char* preset = nullptr;  // in the folder of shaders beside the program
    // Of the picture it is given. Dark lines between 480 of them would be too fine to see, so those
    // filters get the 240 of a television.
    unsigned lines = 480;
};

// The order they are offered in. The sets are those of the Space Jam and cps2recomp ports.
inline constexpr std::array kVideoFilters{
    VideoFilterOption{VideoFilter::Original, "original", "video.filter_original"},
    VideoFilterOption{VideoFilter::LinearSoftening, "linear_softening",
                      "video.filter_linear_softening"},
    VideoFilterOption{VideoFilter::ScaleNxPlus, "scale_nx_plus", "video.filter_scale_nx_plus"},
    VideoFilterOption{VideoFilter::SpriteXbrzAuto, "sprite_xbrz_auto", "video.filter_sprite_xbrz"},
    VideoFilterOption{VideoFilter::CrtGeom, "crt_geom", "CRT Geom", "crt/crt-geom-mini.slangp"},
    VideoFilterOption{VideoFilter::CrtLottes, "crt_lottes", "CRT Lottes", "crt/crt-lottes.slangp"},
    VideoFilterOption{VideoFilter::CrtRoyale, "crt_royale", "CRT Royale", "crt/crt-royale.slangp"},
    VideoFilterOption{VideoFilter::CrtGuest, "crt_guest", "CRT Guest",
                      "crt/crt-guest-advanced-fast.slangp"},
    VideoFilterOption{VideoFilter::CrtLight, "crt_light", "CRT Light", "crt/zfast-crt.slangp"},
    VideoFilterOption{VideoFilter::CrtDosClean, "crt_dos_clean", "CRT DOS Clean",
                      "retro-crisis/crt-dos-clean.slangp"},
    VideoFilterOption{VideoFilter::CrtDosDirty, "crt_dos_dirty", "CRT DOS Dirty",
                      "retro-crisis/crt-dos-dirty.slangp"},
    VideoFilterOption{VideoFilter::CrtDosScanlines, "crt_dos_scanlines", "CRT DOS Lines",
                      "retro-crisis/crt-dos-scanlines.slangp"},
    VideoFilterOption{VideoFilter::Scanlines, "scanlines", "Scanlines",
                      "scanlines/scanline-fract.slangp", 240},
    VideoFilterOption{VideoFilter::ScanlinesStrong, "scanlines_strong", "Scanlines Strong",
                      "pixel-art-scaling/sharp-bilinear-scanlines.slangp", 240},
    VideoFilterOption{VideoFilter::ScanlinesOssc, "scanlines_ossc", "Scanlines OSSC",
                      "scanlines/ossc.slangp", 240},
    VideoFilterOption{VideoFilter::ScanlinesDark, "scanlines_dark", "Scanlines Dark",
                      "scanlines/integer-scaling-scanlines.slangp", 240},
    VideoFilterOption{VideoFilter::XbrzScreen, "xbrz_screen", "xBRZ",
                      "edge-smoothing/xbrz/xbrz-freescale-multipass.slangp"},
    VideoFilterOption{VideoFilter::ScaleFx, "scalefx", "ScaleFX",
                      "edge-smoothing/scalefx/scalefx.slangp"},
};

constexpr const VideoFilterOption& filter_option(VideoFilter filter) noexcept {
    for (const auto& option : kVideoFilters)
        if (option.mode == filter)
            return option;
    return kVideoFilters.front();
}
constexpr const char* filter_preset(VideoFilter filter) noexcept {
    return filter_option(filter).preset;
}

constexpr bool uses_sprite_tags(VideoFilter filter) noexcept {
    return filter == VideoFilter::ScaleNxPlus || filter == VideoFilter::SpriteXbrzAuto ||
           filter == VideoFilter::LinearSoftening;
}

}  // namespace dream::render
