#pragma once

#include <algorithm>
#include <array>
#include <string_view>

namespace dream::render {

enum class Backend { Automatic, Vulkan, OpenGL };

// The order here is also the default probe order. Only compiled devices are candidates.
#if defined(DREAM_WITH_VULKAN) || defined(DREAM_WITH_OPENGL)
inline constexpr std::array kBackends{
#ifdef DREAM_WITH_VULKAN
    Backend::Vulkan,
#endif
#ifdef DREAM_WITH_OPENGL
    Backend::OpenGL,
#endif
};
inline constexpr Backend kDefaultBackend = kBackends.front();
#endif

constexpr const char* backend_name(Backend backend) {
    switch (backend) {
        case Backend::Vulkan:
            return "Vulkan";
        case Backend::OpenGL:
            return "OpenGL 3.3";
        default:
            return "Auto";
    }
}

constexpr const char* backend_key(Backend backend) {
    switch (backend) {
        case Backend::Vulkan:
            return "vulkan";
        case Backend::OpenGL:
            return "opengl";
        default:
            return "auto";
    }
}

constexpr Backend parse_backend(std::string_view key) {
    if (key == "gl")
        return Backend::OpenGL;
    for (auto backend : {Backend::Vulkan, Backend::OpenGL})
        if (key == backend_key(backend))
            return backend;
    return Backend::Automatic;
}

// A GL context is current on the creating thread.
constexpr bool requires_window_thread(Backend backend) noexcept {
    return backend == Backend::OpenGL;
}

constexpr bool supports_advanced_filters(Backend backend) {
    return backend == Backend::Vulkan;
}

template <std::size_t N>
constexpr auto backend_order(Backend preferred, std::array<Backend, N> order) {
    auto it = std::find(order.begin(), order.end(), preferred);
    if (it != order.end())
        std::rotate(order.begin(), it, it + 1);
    return order;
}

}  // namespace dream::render
