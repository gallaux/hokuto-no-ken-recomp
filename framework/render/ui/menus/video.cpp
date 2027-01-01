#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <vector>

#include "dream/render/ui/overlay.h"
#include "dream/render/video_options.h"
#include "dream/runtime/i18n.h"

#include "../widgets.h"

namespace dream::render::ui {

namespace {

constexpr auto kMenuBackends = [] {
    std::array<Backend, kBackends.size() + 1> options{Backend::Automatic};
    std::copy(kBackends.begin(), kBackends.end(), options.begin() + 1);
    return options;
}();

// Restrict the menu and the active filter without replacing a saved preference
// that can be used again when switching to a different renderer.
std::vector<VideoFilterOption> menu_filters(Backend backend, bool sprite_filters_available) {
    [[maybe_unused]] const auto usable = [&](const VideoFilterOption& option) {
        if (option.preset) {
#ifdef DREAM_WITH_OPENGL
            return backend == Backend::OpenGL && screen_filters_available();
#else
            return false;
#endif
        }
        // These need a game that tells its sprites apart.
        return sprite_filters_available &&
               (option.mode == VideoFilter::LinearSoftening || supports_advanced_filters(backend));
    };
    std::vector<VideoFilterOption> options{kVideoFilters.front()};
#ifdef DREAM_EXTRA_FILTERS
    for (const auto& option : std::span(kVideoFilters).subspan(1))
        if (usable(option))
            options.push_back(option);
#endif
    return options;
}

std::size_t filter_index(std::span<const VideoFilterOption> options, VideoFilter preferred) {
    const auto it = std::ranges::find(options, preferred, &VideoFilterOption::mode);
    return it == options.end() ? 0 : static_cast<std::size_t>(it - options.begin());
}

constexpr std::array kSpeeds{25, 50, 60, 70, 80, 90, 100, 110, 120, 130, 150, 175, 200};

}  // namespace

// Not about the picture, so it is on the page of what changes the game.
void ImGuiOverlay::draw_game_speed(float scale) {
    std::vector<std::string> names;
    int current = 6;
    for (std::size_t i = 0; i < kSpeeds.size(); ++i) {
        names.push_back(std::to_string(kSpeeds[i]) + "%");
        if (kSpeeds[i] == speed_)
            current = static_cast<int>(i);
    }
    if (const auto next =
            choice_row("##game_speed", i18n::tr("menu.speed"), scale, names, current)) {
        speed_ = kSpeeds[static_cast<std::size_t>(*next)];
        save_config_toml();
    }
}

ImGuiOverlay::Display ImGuiOverlay::display() const {
    const auto filter = video_filter();
    std::lock_guard lock(mutex_);
    return {filter, screen_mode_, wide_, speed_, stretch_};
}

void ImGuiOverlay::set_screen_mode(int mode) {
    std::lock_guard lock(mutex_);
    if (screen_mode_ == mode)
        return;
    screen_mode_ = mode;
    save_config_toml();
}

ImGuiOverlay::Actions ImGuiOverlay::change_display(int filter, bool wide, int speed, bool stretch,
                                                   bool reset) {
    std::lock_guard lock(mutex_);
    Actions actions;
    const auto turned = [](std::size_t at, int by, std::size_t count) {
        const int n = static_cast<int>(count);
        return static_cast<std::size_t>(((static_cast<int>(at) + by) % n + n) % n);
    };
    const auto options = menu_filters(active_backend_, sprite_filters_available_);
    const auto now = filter_index(options, video_filter_);
    video_filter_ = options[reset ? 0 : turned(now, filter, options.size())].mode;
    const auto at = std::ranges::lower_bound(kSpeeds, speed_.load()) - kSpeeds.begin();
    if (speed == kDefaultSpeed)
        speed_ = kDefaultSpeed;
    else if (speed)
        speed_ = kSpeeds[turned(static_cast<std::size_t>(at), speed, kSpeeds.size())];
    wide_ = !reset && wide_ != wide;
    stretch_ = !reset && stretch_ != stretch;
    save_config_toml();
    actions.video_filter = video_filter_;
    actions.presentation_changed = true;
    return actions;
}

PresentationOptions ImGuiOverlay::presentation() const {
    std::lock_guard lock(mutex_);
    return {crop_enabled_ && !crop_locked_ ? crop_ : VerticalCrop{}, stretch_, wide_};
}

void ImGuiOverlay::set_crop(VerticalCrop crop) {
    std::lock_guard lock(mutex_);
    crop_ = crop.available() ? crop : VerticalCrop{};
    crop_enabled_ = false;
}

void ImGuiOverlay::set_crop_locked(bool locked) {
    std::lock_guard lock(mutex_);
    crop_locked_ = locked;
}

VideoFilter ImGuiOverlay::video_filter() const {
    std::lock_guard lock(mutex_);
    const auto options = menu_filters(active_backend_, sprite_filters_available_);
    return options[filter_index(options, video_filter_)].mode;
}

void ImGuiOverlay::set_sprite_filters_available(bool available) {
    std::lock_guard lock(mutex_);
    sprite_filters_available_ = available;
}

void ImGuiOverlay::draw_video_page(Actions& actions, float scale) {
    draw_title(dream::i18n::tr("menu.video"), scale);
    draw_patches(actions, scale, PatchPage::Display, true);

    if (kBackends.size() > 1 && !match_mode_) {
        std::vector<std::string> backends;
        backends.reserve(kMenuBackends.size());
        int current = -1;
        for (const auto backend : kMenuBackends) {
            if (backend == preferred_backend_)
                current = static_cast<int>(backends.size());
            backends.emplace_back(backend == Backend::Automatic
                                      ? dream::i18n::tr("video.backend_auto")
                                      : backend_name(backend));
        }
        // A shared config may prefer a backend that this build does not include.
        const auto* missing = current < 0 ? backend_name(preferred_backend_) : nullptr;
        if (const auto next = choice_row("##video_backend", dream::i18n::tr("video.backend"), scale,
                                         backends, current, 0, true, missing)) {
            preferred_backend_ = kMenuBackends[static_cast<std::size_t>(*next)];
            backend_changed_ = true;
            save_config_toml();
        }
        nav().row("##active_backend", dream::i18n::tr("video.backend_active"), scale,
                  backend_name(active_backend_), false, RowKind::Disabled);
        if (backend_fallback_)
            draw_centered_text(dream::i18n::tr("video.backend_fallback"), kHintCol);
        if (backend_changed_ &&
            nav().row("##apply_backend", dream::i18n::tr("video.backend_restart"), scale))
            actions.restart_renderer = true;
    }
    const auto options = menu_filters(active_backend_, sprite_filters_available_);
    if (options.size() > 1) {
        std::vector<std::string> filters;
        filters.reserve(options.size());
        for (const auto& option : options)
            filters.emplace_back(option.preset ? option.label : dream::i18n::tr(option.label));
        const int index = static_cast<int>(filter_index(options, video_filter_));
        if (const auto next = choice_row("##video_filter", dream::i18n::tr("video.filter"), scale,
                                         filters, index)) {
            video_filter_ = options[static_cast<std::size_t>(*next)].mode;
            save_config_toml();
            actions.video_filter = video_filter_;
        }
    }

    if (const auto mode = choice_row(
            "##screen_mode", i18n::tr("video.screen"), scale,
            {i18n::tr("video.window"), i18n::tr("video.borderless"), i18n::tr("video.fullscreen")},
            screen_mode_))
        actions.screen_mode = *mode;

    if (crop_.available()) {
        const auto label = i18n::format("video.crop", {std::to_string(crop_.visible_height())});
        if (crop_locked_) {
            nav().row("##video_crop", label.c_str(), scale, i18n::tr("video.crop_locked"), false,
                      RowKind::Disabled);
        } else if (const auto crop = toggle_row("##video_crop", label.c_str(), scale, crop_enabled_,
                                                match_crop_)) {
            crop_enabled_ = *crop;
            save_config_toml();
            actions.presentation_changed = true;
        }
    }

    if (const auto wide = toggle_row("##video_wide", i18n::tr("video.widescreen"), scale, wide_)) {
        wide_ = *wide;
        save_config_toml();
        actions.presentation_changed = true;
    }

    if (const auto stretch =
            toggle_row("##video_stretch", i18n::tr("video.stretch"), scale, stretch_)) {
        stretch_ = *stretch;
        save_config_toml();
        actions.presentation_changed = true;
    }
    draw_patches(actions, scale, PatchPage::Display);
    draw_language_row(actions, scale);

    draw_rule(scale);
    if (nav().row("##back6", dream::i18n::tr("ui.back"), scale))
        page_ = Page::Main;

    draw_rule(scale);
    if (has_patches(PatchPage::Display))
        draw_patch_note(PatchPage::Display, scale);
    else
        draw_centered_text(dream::i18n::tr("video.hint"), kHintCol);
}

}  // namespace dream::render::ui
