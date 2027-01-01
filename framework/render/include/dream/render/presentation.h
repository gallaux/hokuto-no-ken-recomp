#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <numeric>

namespace dream::render {

struct PresentationRect {
    std::uint32_t x = 0, y = 0, width = 0, height = 0;
};

// Fill the largest centred rectangle at the guest's aspect ratio. The presenter chooses nearest
// sampling when that rectangle is an exact enlargement of the source texture.
constexpr PresentationRect fit_presentation(std::uint32_t target_width, std::uint32_t target_height,
                                            std::uint32_t guest_width,
                                            std::uint32_t guest_height) noexcept {
    if (!target_width || !target_height || !guest_width || !guest_height)
        return {};

    const auto divisor = std::gcd(guest_width, guest_height);
    const auto aspect_width = guest_width / divisor;
    const auto aspect_height = guest_height / divisor;
    const auto units = std::min(target_width / aspect_width, target_height / aspect_height);
    if (units) {
        const auto width = units * aspect_width;
        const auto height = units * aspect_height;
        return {(target_width - width) / 2, (target_height - height) / 2, width, height};
    }

    // An unusually small surface may not have room for one exact aspect-ratio unit.
    auto width = target_width;
    auto height = target_height;
    const auto width_ratio = static_cast<std::uint64_t>(target_width) * guest_height;
    const auto height_ratio = static_cast<std::uint64_t>(target_height) * guest_width;
    if (width_ratio > height_ratio)
        width = std::max(1u, static_cast<std::uint32_t>(height_ratio / guest_height));
    else
        height = std::max(1u, static_cast<std::uint32_t>(width_ratio / guest_width));
    return {(target_width - width) / 2, (target_height - height) / 2, width, height};
}

// A game can opt into trimming rows from the native 480-line picture. An
// empty or invalid interval leaves the full picture and no crop control.
struct VerticalCrop {
    static constexpr std::uint32_t lines = 480;
    std::uint32_t top = 0, bottom = 0;

    constexpr bool available() const noexcept {
        return (top || bottom) && top < lines && bottom < lines - top;
    }

    constexpr std::uint32_t visible_height(std::uint32_t height = lines) const noexcept {
        if (!available())
            return height;
        return static_cast<std::uint32_t>(std::uint64_t{height} * (lines - top - bottom) / lines);
    }

    constexpr float top_uv() const noexcept {
        return available() ? static_cast<float>(top) / lines : 0.0f;
    }
    constexpr float bottom_uv() const noexcept {
        return available() ? static_cast<float>(bottom) / lines : 0.0f;
    }
    constexpr float uv_span() const noexcept { return 1.0f - (top_uv() + bottom_uv()); }
};

// Only the final scanout may stretch. The offscreen render size and sprite
// filters continue to use the aspect-fitted viewport from plan_draw.
struct PresentationOptions {
    VerticalCrop crop{};
    bool stretch = false;
    bool wide = false;  // 16:9: 640x480 stays in the middle, with a sixth more on either side

    constexpr std::uint32_t visible_height(std::uint32_t guest_height = 480) const noexcept {
        return crop.visible_height(guest_height);
    }

    constexpr PresentationRect viewport(std::uint32_t width, std::uint32_t height,
                                        std::uint32_t guest_width = 640,
                                        std::uint32_t guest_height = 480) const noexcept {
        if (!width || !height || !guest_width || !guest_height)
            return {};
        if (stretch)
            return {0, 0, width, height};
        if (wide)
            return fit_presentation(width, height, 16 * visible_height(guest_height),
                                    9 * guest_height);
        return fit_presentation(width, height, guest_width, visible_height(guest_height));
    }

    // Where a place in the window, from 0 to 1, is in the guest's picture of 640x480. What a wide
    // picture has beside it is below 0 and above 640.
    constexpr std::array<float, 2> guest_place(float x, float y, std::uint32_t width,
                                               std::uint32_t height) const noexcept {
        const auto shown = viewport(width, height);
        const float across = (x * static_cast<float>(width) - static_cast<float>(shown.x)) /
                             static_cast<float>(std::max(shown.width, 1u));
        const float down = (y * static_cast<float>(height) - static_cast<float>(shown.y)) /
                           static_cast<float>(std::max(shown.height, 1u));
        return {320 + (across - 0.5f) * (wide ? 480.0f * 16 / 9 : 640.0f),
                (crop.top_uv() + down * crop.uv_span()) * 480};
    }
};

// Two steps equal the guest's native size. Round down to the requested half or whole step
// and preserve the guest's native resolution when the window is smaller.
constexpr unsigned render_scale_steps(std::uint32_t viewport_width, std::uint32_t guest_width,
                                      bool half_steps, unsigned fixed_steps = 0) noexcept {
    unsigned steps = fixed_steps;
    if (!steps) {
        const auto viewport_steps =
            guest_width ? std::uint64_t{viewport_width} * 2 / guest_width : 2;
        steps =
            static_cast<unsigned>(std::clamp(viewport_steps, std::uint64_t{2}, std::uint64_t{8}));
    }
    return half_steps ? steps : steps - steps % 2;
}

}  // namespace dream::render
