#pragma once

#include "dream/render/ui/overlay.h"

#ifdef DREAM_WITH_VULKAN
#include <vulkan/vulkan.h>
#endif

namespace dream::render {
class Window;
}

namespace dream::render::ui {

// Lives inside a graphics device. Tear down ImGui's driver bindings while that
// device and its window are still valid. Menu state belongs to the caller.
class OverlayDevice {
public:
    explicit OverlayDevice(ImGuiOverlay& menu) : menu_(menu) {}
    ~OverlayDevice();
    OverlayDevice(const OverlayDevice&) = delete;
    OverlayDevice& operator=(const OverlayDevice&) = delete;

#ifdef DREAM_WITH_OPENGL
    bool init_opengl(Window& window);
#endif
    using Actions = ImGuiOverlay::Actions;
    using OverlayState = ImGuiOverlay::OverlayState;
#ifdef DREAM_WITH_VULKAN
    bool init(Window& window);
    Actions draw_overlay(const OverlayState& state, VkCommandBuffer cmd = VK_NULL_HANDLE);
#else
    Actions draw_overlay(const OverlayState& state);
#endif

private:
    void destroy();
    ImGuiOverlay& menu_;
    Window* window_ = nullptr;
#ifdef DREAM_WITH_VULKAN
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
#endif
    bool initialized_ = false;
};
}  // namespace dream::render::ui
