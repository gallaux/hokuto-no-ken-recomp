#include "dream/render/frontend/device.h"

#include <array>
#include <utility>

#include "dream/render/frontend/presenter.h"
#include "dream/render/window.h"
#ifdef DREAM_WITH_OPENGL
#include "dream/render/gl/renderer.h"
#endif

namespace dream::render::frontend {
#ifdef DREAM_WITH_VULKAN
std::unique_ptr<Device> make_vulkan_device(ui::ImGuiOverlay& menu);
#endif

namespace {

#ifdef DREAM_WITH_OPENGL
bool init_overlay(ui::OverlayDevice& overlay, Window& window, gl::Renderer&) {
    return overlay.init_opengl(window);
}
#endif

// Drivers with textures as targets and a swap at the end. Choose the
// concrete type once per window, with no dispatch in the polygon loop.
#ifdef DREAM_WITH_OPENGL
template <class Renderer, class Target>
class SurfaceDevice final : public Device {
public:
    explicit SurfaceDevice(ui::ImGuiOverlay& menu) : overlay_(menu) {}
    static constexpr bool has_sprite_compute =
        requires(Renderer& r) { r.set_sprite_filter(SpriteFilter{}, 0u); };
    Renderer api;
    std::array<Target, kTargetCapacity> images;
    Target scratch;

    bool start(Window& window, bool validation, std::span<const std::uint8_t> vram,
               TextureTransform transform) override {
        host_ = &window;
        const auto vsync = window.present_mode() != Window::PresentMode::Immediate;
        // Probe both the depth target and swap chain so fallback still happens before boot.
        const auto size = window.drawable_extent();
        if (!api.create(window.sdl_window(), vsync, validation) ||
            !api.resize_target(scratch, kGuestWidth, kGuestHeight) ||
            (size.width && size.height &&
             (!api.begin_present(size.width, size.height) || !api.end_present(false)))) {
            error_ = api.error();
            return false;
        }
        api.set_memory(vram, std::move(transform));
        if (!init_overlay(overlay_, window, api)) {
            error_ = "Overlay initialization failed";
            return false;
        }
        return true;
    }

    PresentationRect extent() const override {
        const auto size = host_->drawable_extent();
        return {0, 0, size.width, size.height};
    }
    void invalidate(std::uint32_t begin, std::uint32_t end) override {
        api.invalidate_range(begin, end);
    }
    bool set_palette(const std::uint32_t* words, PaletteFormat format) override {
        return api.set_palette(words, format);
    }
    std::uint64_t texture_hash(const Polygon& polygon) const override {
        return api.texture_hash(polygon);
    }
    TextureCounts texture_counts() override { return {api.decoded, api.failed, api.overwritten}; }

    DrawStatus draw(const DrawRequest& request, DrawResult& result) override {
        auto& image = request.target ? images[*request.target] : scratch;
        const auto& plan = request.plan;
        const auto filter = plan.sprites(plan.width);
        const auto submit = [&] {
            if (!api.resize_target(image, plan.width, plan.height))
                return false;
            if constexpr (has_sprite_compute) {
                api.set_sprite_filter(filter.algorithm, filter.level);
                return api.render(image, request.frame, request.alpha_ref, request.fog,
                                  plan.integer_step(plan.width), request.textures_ready);
            } else {
                api.linear_level = !plan.writeback && plan.filter == VideoFilter::LinearSoftening
                                       ? filter.level
                                       : 0u;
                return api.render(image, request.frame, request.alpha_ref, request.fog,
                                  request.textures_ready);
            }
        };
        if (!submit())
            return failure();
        result.width = image.width;
        result.height = image.height;
        if (request.target) {
            result.requested_level = filter.level;
            result.filtered_quads = api.filtered_sprite_quads();
            if constexpr (has_sprite_compute) {
                result.fallbacks = api.sprite_fallbacks();
                result.cache = api.sprite_cache_stats();
                result.active_level = filter.level;
            } else {
                result.active_level = api.linear_level;
            }
        }
        if (plan.writeback) {
            if (!api.readback(image, readback_))
                return failure();
            result.pixels = readback_.data();
        }
        return DrawStatus::Complete;
    }

    PresentResult present(const Scanout& frame, Slot target,
                          const std::function<void()>& invalidate_targets) override {
        return Presenter{frame, overlay_}.present_surface(*this, target, invalidate_targets);
    }
    bool take_filter_failure() override {
        if constexpr (requires { api.screen_filter; })
            return api.screen_filter.take_failure();
        else
            return false;
    }
    const std::uint32_t* readback(std::size_t slot) override {
        return api.readback(images[slot], readback_) ? readback_.data() : nullptr;
    }
    bool read_presented(std::vector<std::uint8_t>& rgb, std::uint32_t& width,
                        std::uint32_t& height) override {
        return api.read_presented(rgb, width, height);
    }

private:
    Window* host_ = nullptr;
    std::vector<std::uint32_t> readback_;
    ui::OverlayDevice overlay_;

    DrawStatus failure() {
        error_ = api.error();
        return DrawStatus::Failed;
    }
};
#endif
}  // namespace

std::unique_ptr<Device> make_device(Backend backend, ui::ImGuiOverlay& menu) {
    switch (backend) {
#ifdef DREAM_WITH_VULKAN
        case Backend::Vulkan:
            return make_vulkan_device(menu);
#endif
#ifdef DREAM_WITH_OPENGL
        case Backend::OpenGL:
            return std::make_unique<SurfaceDevice<gl::Renderer, gl::Target>>(menu);
#endif
        default:
            return nullptr;
    }
}
}  // namespace dream::render::frontend
