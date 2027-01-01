#include <algorithm>
#include <cstdio>
#include <string_view>

#include "dream/render/ui/overlay.h"
#include "dream/runtime/i18n.h"

#include "../widgets.h"

namespace dream::render::ui {

void ImGuiOverlay::set_game_menu(std::string title, const std::vector<PatchMenuEntry>& entries) {
    std::lock_guard lock(mutex_);
    title_ = std::move(title);
    patches_dirty_notice_ = false;
    patches_.clear();
    patches_.reserve(entries.size());
    for (const auto& entry : entries) patches_.push_back({entry, entry.option.default_value});
}

void ImGuiOverlay::sync_patch_value(std::string_view key, int value) {
    std::lock_guard lock(mutex_);
    for (auto& item : patches_) {
        if (item.menu.live && item.menu.key == key && item.menu.option.accepts(value)) {
            item.value = value;
            break;
        }
    }
}

void ImGuiOverlay::turn_patch(std::string_view key, int by) {
    std::lock_guard lock(mutex_);
    for (auto& item : patches_) {
        auto& value = item.value;
        const auto& menu = item.menu;
        if (menu.key != key)
            continue;
        const int count = menu.option.last - menu.option.first + 1;
        const int next = value - menu.option.first + by;
        value = menu.option.first + (next % count + count) % count;
        patches_dirty_notice_ = true;
        save_config_toml();
    }
}

int ImGuiOverlay::patch_choice(std::string_view key) const {
    std::lock_guard lock(mutex_);
    for (const auto& item : patches_)
        if (item.menu.key == key)
            return item.shown();
    return 0;
}

bool ImGuiOverlay::patch_shown(const PatchMenuEntry& entry) const {
    if (!entry.needs_key)
        return true;
    for (const auto& item : patches_)
        if (std::string_view(item.menu.key) == entry.needs_key)
            return item.menu.running.value_or(item.value) == entry.needs_value;
    return true;
}

bool ImGuiOverlay::has_patches(PatchPage group) const {
    return std::ranges::any_of(patches_, [&](const auto& item) {
        return item.menu.page == group && patch_shown(item.menu);
    });
}

void ImGuiOverlay::draw_patches(Actions& actions, float scale, PatchPage group, bool above) {
    if (above || group != PatchPage::Display)
        noted_patch_ = patches_.size();
    for (std::size_t i = 0; i < patches_.size(); ++i) {
        auto& patch = patches_[i];
        if (patch.menu.page != group || patch.menu.above != above || !patch_shown(patch.menu))
            continue;
        if (patch.menu.separator_before)
            draw_rule(scale);
        char id[32];
        std::snprintf(id, sizeof id, "##patch_%zu", i);
        if (patch.menu.action) {
            const auto row = nav().row(id, i18n::tr(patch.menu.label), scale, ">", false,
                                       patch.value ? RowKind::Action : RowKind::Disabled);
            if (nav().selected(id))
                noted_patch_ = i;
            if (row.activate) {
                actions.live_patch.emplace(patch.menu.key, 1);
                actions.resume = true;
            }
            continue;
        }
        const int shown = patch.shown();
        const auto next =
            option_row(id, i18n::tr(patch.menu.label), scale, patch.menu.option, shown);
        if (nav().selected(id))
            noted_patch_ = i;
        if (!next)
            continue;
        if (patch.menu.live)
            actions.live_patch.emplace(patch.menu.key, *next);
        if (patch.menu.shared)
            patch.value = *next;
        if (patch.menu.persistent()) {
            patch.value = *next;
            if (patch.menu.running) {
                patch.chosen = true;
                actions.patch_chosen = true;
            }
            save_config_toml();
            if (!patch.menu.live)
                patches_dirty_notice_ = true;
        }
    }
}

// What the chosen line does, and how the page works.
void ImGuiOverlay::draw_patch_note(PatchPage group, float scale) {
    if (noted_patch_ < patches_.size() && patches_[noted_patch_].menu.page == group)
        draw_sentence(i18n::tr(patches_[noted_patch_].menu.description), kHintCol, scale);
    const bool notice = group != PatchPage::Cheats && patches_dirty_notice_;
    draw_centered_text(i18n::tr(notice ? "patch.saved_notice" : "patch.hint"),
                       notice ? kTitleCol : kHintCol);
}

void ImGuiOverlay::draw_cheats_page(Actions& actions, float scale) {
    draw_title(i18n::tr("menu.cheats"), scale, true);
    draw_patches(actions, scale, PatchPage::Cheats);
    draw_rule(scale);
    if (nav().row("##back3", i18n::tr("ui.back"), scale))
        page_ = parent_page(page_);
    draw_rule(scale);
    draw_patch_note(PatchPage::Cheats, scale);
}

}  // namespace dream::render::ui
