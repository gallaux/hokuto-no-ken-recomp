#include "dream/render/backend.h"

#include "doctest.h"

namespace {
using namespace dream::render;
constexpr std::array both{Backend::Vulkan, Backend::OpenGL};

TEST_CASE("window thread: a context stays on its owner") {
    CHECK(requires_window_thread(Backend::OpenGL));
    CHECK_FALSE(requires_window_thread(Backend::Vulkan));
}

template <std::size_t N>
void check_backend_order(const std::array<Backend, N>& available) {
    CHECK(backend_order(Backend::Automatic, available) == available);
    for (const auto first : available) {
        auto order = backend_order(first, available);
        CHECK(order.front() == first);
        CHECK(std::is_permutation(order.begin(), order.end(), available.begin()));
        // Simulate all combinations of supported and unsupported graphics drivers.
        for (unsigned mask = 0; mask < (1u << N); ++mask) {
            auto works = [&](Backend b) {
                const auto pos = std::find(available.begin(), available.end(), b);
                return mask & (1u << static_cast<unsigned>(pos - available.begin()));
            };
            auto found = std::find_if(order.begin(), order.end(), works);
            if (!mask)
                CHECK(found == order.end());
            else {
                REQUIRE(found != order.end());
                const auto expected =
                    works(first) ? first : *std::find_if(available.begin(), available.end(), works);
                CHECK(*found == expected);
            }
        }
    }
}

TEST_CASE("renderer selection: prefer the requested device and try each remaining backend once") {
    check_backend_order(both);
    constexpr std::array only_gl{Backend::OpenGL};
    CHECK(backend_order(Backend::Vulkan, only_gl) == only_gl);
}

TEST_CASE("renderer settings: config values round trip and advanced filters need compute") {
    for (const auto backend : both) CHECK(parse_backend(backend_key(backend)) == backend);
    CHECK(parse_backend("auto") == Backend::Automatic);
    CHECK(parse_backend("dx11") == Backend::Automatic);  // from settings of an older version
    CHECK(parse_backend("gl") == Backend::OpenGL);
    CHECK(supports_advanced_filters(Backend::Vulkan));
    CHECK_FALSE(supports_advanced_filters(Backend::OpenGL));
}
}  // namespace
