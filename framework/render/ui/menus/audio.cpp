#include "dream/render/ui/overlay.h"
#include "dream/runtime/i18n.h"

#include "../widgets.h"

namespace dream::render::ui {

void ImGuiOverlay::set_audio_menu(AudioMenu menu) {
    std::lock_guard lock(mutex_);
    audio_menu_ = menu;
}

AudioLevels ImGuiOverlay::audio_levels() const {
    std::lock_guard lock(mutex_);
    if (audio_menu_ == AudioMenu::Hidden)
        return {};
    // Unclassified channels all map to effects. Keep stored preferences for
    // profiles with a classifier, but apply only master gain without one.
    return audio_menu_ == AudioMenu::Groups ? audio_levels_ : AudioLevels{audio_levels_.master};
}

void ImGuiOverlay::draw_audio_page(Actions& actions, float scale) {
    using dream::i18n::tr;
    draw_title(tr("menu.audio"), scale);

    const auto adjust = [&](const char* id, const char* label, int& level) {
        constexpr auto volume = MenuOption::number(0, 100, 5, 100, "audio.percent");
        if (const auto next = option_row(id, tr(label), scale, volume, level)) {
            level = *next;
            save_config_toml();
        }
    };
    adjust("##master", "audio.master", audio_levels_.master);
    if (audio_menu_ == AudioMenu::Groups) {
        adjust("##music", "audio.music", audio_levels_.music);
        adjust("##effects", "audio.effects", audio_levels_.effects);
        adjust("##voice", "audio.voice", audio_levels_.voice);
    }

    if (has_patches(PatchPage::Sound)) {
        ImGui::Separator();
        draw_patches(actions, scale, PatchPage::Sound);
    }
    ImGui::Separator();
    if (nav().row("##back", tr("ui.back"), scale))
        page_ = Page::Main;
    ImGui::Separator();
    if (has_patches(PatchPage::Sound))
        draw_patch_note(PatchPage::Sound, scale);
    else
        draw_centered_text(tr("audio.hint"), kHintCol);
}

}  // namespace dream::render::ui
