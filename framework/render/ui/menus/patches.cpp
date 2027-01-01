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

// Some changes ask first. True while the question is open.
bool ImGuiOverlay::draw_restart_question(Actions& actions, float scale) {
    if (!asked_patch_)
        return false;
    auto& [index, value] = *asked_patch_;
    auto& patch = patches_[index];
    draw_centered_text((std::string(i18n::tr(patch.menu.label)) + ": " +
                        (patch.menu.option.labels.empty()
                             ? std::to_string(value)
                             : patch.menu.option.labels[static_cast<std::size_t>(value)]))
                           .c_str(),
                       kTitleCol);
    draw_centered_text(i18n::tr("patch.ask_restart"), kTitleCol);
    ImGui::Spacing();
    if (nav().row("##restart_yes", i18n::tr("patch.yes"), scale)) {
        patch.value = value;
        patch.menu.running = value;
        save_config_toml();
        actions.restart = actions.patch_chosen = true;
        asked_patch_.reset();
    } else if (nav().row("##restart_no", i18n::tr("patch.no"), scale)) {
        asked_patch_.reset();
    }
    return true;
}

void ImGuiOverlay::draw_patches(Actions& actions, float scale, PatchPage group) {
    noted_patch_ = patches_.size();
    for (std::size_t i = 0; i < patches_.size(); ++i) {
        auto& patch = patches_[i];
        if (patch.menu.page != group || !patch_shown(patch.menu))
            continue;
        if (patch.menu.separator_before)
            ImGui::Separator();
        char id[32];
        std::snprintf(id, sizeof id, "##patch_%zu", i);
        const int shown = patch.menu.running.value_or(patch.value);
        const auto next =
            option_row(id, i18n::tr(patch.menu.label), scale, patch.menu.option, shown);
        if (nav().selected(id))
            noted_patch_ = i;
        if (!next)
            continue;
        if (patch.menu.ask_restart) {
            if (*next != shown)
                asked_patch_ = {i, *next};
            continue;
        }
        if (patch.menu.live)
            actions.live_patch.emplace(patch.menu.key, *next);
        if (patch.menu.persistent()) {
            patch.value = *next;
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
    ImGui::Separator();
    if (nav().row("##back3", i18n::tr("ui.back"), scale))
        page_ = parent_page(page_);
    ImGui::Separator();
    draw_patch_note(PatchPage::Cheats, scale);
}

}  // namespace dream::render::ui
