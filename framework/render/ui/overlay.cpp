#include "dream/render/ui/overlay.h"

#include <algorithm>
#include <cstdio>

#include "dream/runtime/i18n.h"

#include "widgets.h"

namespace dream::render::ui {

void ImGuiOverlay::set_lobby_available(bool available) {
    std::lock_guard lock(mutex_);
    lobby_available_ = available;
}

void ImGuiOverlay::set_custom_menu(std::function<void(float)> draw) {
    std::lock_guard lock(mutex_);
    custom_menu_ = std::move(draw);
}

void ImGuiOverlay::set_match_mode(bool crop_enabled) {
    std::lock_guard lock(mutex_);
    match_mode_ = true;
    custom_menu_ = {};
    match_crop_ = crop_enabled;
    crop_enabled_ = match_crop_;
    crop_locked_ = false;
    page_ = Page::Main;
    player_tab_ = 0;
    choices_.reset();
    last_drawn_page_.reset();
}

ImGuiOverlay::Page ImGuiOverlay::parent_page(Page page) {
    switch (page) {
        case Page::SystemInput:
        case Page::GameInput:
        case Page::ComboList:
            return Page::Input;
        case Page::ComboDetail:
            return Page::ComboList;
        case Page::Arcade:
        case Page::Cheats:
            return Page::Extra;
        default:
            return Page::Main;
    }
}

void ImGuiOverlay::reset_input() {
    event_bytes_.clear();
    reset_menu_input_ = true;
}

bool ImGuiOverlay::handle_back() {
    std::lock_guard lock(mutex_);
    reset_input();
    if (choices_) {
        choices_.reset();
        return true;
    }
    const bool closes = page_ == Page::Main || page_ == Page::Quit;
    page_ = parent_page(page_);
    if (closes)
        return false;
    return true;
}

void ImGuiOverlay::show_controls() {
    std::lock_guard lock(mutex_);
    choices_.reset();
    page_ = Page::GameInput;
}

void ImGuiOverlay::ask_quit() {
    std::lock_guard lock(mutex_);
    choices_.reset();
    reset_input();
    last_drawn_page_.reset();
    page_ = Page::Quit;
    navigation_[static_cast<std::size_t>(page_)].select_on_open(0);
}

void ImGuiOverlay::reopen_menu() {
    std::lock_guard lock(mutex_);
    if (page_ == Page::Quit)
        page_ = Page::Main;
    // Tab hides the current page. Returning with Esc is a separate operation.
    reset_input();
    last_drawn_page_.reset();
    if (!match_mode_ && !config_path_.empty())
        load_patches_from_file(config_path_);
}

void ImGuiOverlay::draw_main_page(Actions& actions, float scale) {
    draw_title(title_.c_str(), scale);

    if (nav().row("##resume", i18n::tr(match_mode_ ? "menu.resume_match" : "menu.resume"), scale))
        actions.resume = true;
    draw_rule(scale);

    // As the game's own Option screen has them.
    if (!match_mode_ && nav().row("##game", i18n::tr("menu.game"), scale, ">"))
        page_ = Page::Game;
    if (nav().row("##input", i18n::tr("menu.input"), scale, ">"))
        page_ = Page::Input;
    if (nav().row("##video", i18n::tr("menu.video"), scale, ">"))
        page_ = Page::Video;
    if (audio_menu_ != AudioMenu::Hidden &&
        nav().row("##audio", i18n::tr("menu.audio"), scale, ">"))
        page_ = Page::Audio;
    if (!match_mode_ && nav().row("##extra", i18n::tr("menu.extra"), scale, ">"))
        page_ = Page::Extra;
    draw_rule(scale);

    if (!match_mode_) {
        if (lobby_available_ && nav().row("##lan", i18n::tr("menu.lan"), scale, ">"))
            actions.open_lobby = true;
        if (nav().row("##states", i18n::tr("menu.states"), scale, ">"))
            page_ = Page::States;
        draw_rule(scale);
        if (nav().row("##restart", i18n::tr("menu.restart"), scale))
            actions.restart = true;
    }
    if (nav().row("##exit", i18n::tr(match_mode_ ? "menu.leave_match" : "menu.exit"), scale))
        actions.quit = true;

    draw_rule(scale);
    draw_centered_text(i18n::tr("menu.main_hint"), kHintCol);
}

// How a match is played.
void ImGuiOverlay::draw_game_page(Actions& actions, float scale) {
    draw_title(i18n::tr("menu.game"), scale);
    draw_patches(actions, scale, PatchPage::Game);
    draw_game_speed(scale);
    draw_rule(scale);
    if (nav().row("##back", i18n::tr("ui.back"), scale))
        page_ = parent_page(page_);
    draw_rule(scale);
    draw_patch_note(PatchPage::Game, scale);
}

// What else there is.
void ImGuiOverlay::draw_extra_page(Actions& actions, float scale) {
    draw_title(i18n::tr("menu.extra"), scale);
    draw_patches(actions, scale, PatchPage::Extra);
    if (!arcade_settings_.empty() &&
        nav().row("##arcade_settings", i18n::tr("menu.arcade_settings"), scale, ">"))
        page_ = Page::Arcade;
    if (has_patches(PatchPage::Cheats) &&
        nav().row("##cheats", i18n::tr("menu.cheats"), scale, ">"))
        page_ = Page::Cheats;
    draw_rule(scale);
    if (nav().row("##back", i18n::tr("ui.back"), scale))
        page_ = parent_page(page_);
    draw_rule(scale);
    draw_patch_note(PatchPage::Extra, scale);
}

void ImGuiOverlay::draw_language_row(Actions& actions, float scale) {
    auto& catalog = dream::i18n::global();
    const auto& locales = catalog.locales();
    std::vector<std::string> languages;
    int current = 0;
    int initial = 0;
    for (const auto& locale : locales) {
        if (locale.code == "en")
            initial = static_cast<int>(languages.size());
        if (locale.code == catalog.language())
            current = static_cast<int>(languages.size());
        languages.push_back(locale.name);
    }
    if (const auto next = choice_row("##language", dream::i18n::tr("menu.language"), scale,
                                     languages, current, initial)) {
        catalog.set_language(locales[*next].code);
        arcade_map_.language = catalog.language();
        actions.bindings_changed = true;
    }
}

void ImGuiOverlay::sync_slots(unsigned current, const std::array<std::string, 9>& labels) {
    std::lock_guard lock(mutex_);
    current_slot_ = current >= 1 && current <= labels.size() ? current : 1;
    slot_labels_ = labels;
}

void ImGuiOverlay::draw_states_page(Actions& actions, float scale) {
    draw_title(dream::i18n::tr("menu.states"), scale);
    if (menu_skin)
        scale *= 0.85f;  // all nine at once

    std::vector<std::string> slots;
    for (unsigned i = 1; i <= slot_labels_.size(); ++i) slots.push_back(std::to_string(i));
    if (const auto next = choice_row("##current", i18n::tr("state.current_slot"), scale, slots,
                                     static_cast<int>(current_slot_) - 1))
        actions.select_slot = static_cast<unsigned>(*next + 1);
    if (nav().row("##save", dream::i18n::tr("state.save"), scale, "F7"))
        actions.save_slot = true;
    if (nav().row("##load", dream::i18n::tr("state.load"), scale, "F8"))
        actions.load_slot = true;
    if (actions.save_slot || actions.load_slot)
        actions.select_slot = current_slot_;

    draw_rule(scale, 6);
    for (unsigned i = 0; i < slot_labels_.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const bool current = current_slot_ == i + 1;
        auto label = dream::i18n::format("state.slot_name", {std::to_string(i + 1)});
        if (current)
            label += std::string("  (") + dream::i18n::tr("ui.current") + ")";
        if (nav().row("##slot", label.c_str(), scale, slot_labels_[i].c_str(), current) && !current)
            actions.select_slot = i + 1;
        ImGui::PopID();
    }
    if (actions.select_slot)
        current_slot_ = actions.select_slot;

    draw_rule(scale, 6);
    if (nav().row("##back", dream::i18n::tr("ui.back"), scale))
        page_ = Page::Main;
    draw_rule(scale, 6);
    draw_centered_text(dream::i18n::tr("state.hint"), kHintCol);
}

namespace {
constexpr float kPageWide = 584, kPageTop = 106;
}

MenuHeading ImGuiOverlay::heading() const {
    switch (page_) {
        case Page::Main:
        case Page::Quit:
            return MenuHeading::Main;
        case Page::Video:
            return MenuHeading::Display;
        case Page::Audio:
            return MenuHeading::Sound;
        case Page::States:
            return MenuHeading::States;
        case Page::Game:
            return MenuHeading::Game;
        case Page::Extra:
        case Page::Arcade:
        case Page::Cheats:
            return MenuHeading::Extra;
        default:
            return MenuHeading::Controls;
    }
}

// Places as on the PS2's Option pages. The game stays visible, to see what a setting does.
void ImGuiOverlay::draw_backdrop(float scale) const {
    const auto size = ImGui::GetIO().DisplaySize;
    const auto texture = ImGui::GetIO().Fonts->TexID;
    const float top = (size.y - 480 * scale) / 2;
    auto* draw = ImGui::GetBackgroundDrawList();
    draw->AddRectFilled(ImVec2(0, 0), size, IM_COL32(6, 3, 3, 205));
    const auto& bar = menu_skin.bar;
    draw->AddRectFilled(ImVec2(0, top + 36 * scale), ImVec2(size.x, top + (34 + bar.h) * scale),
                        IM_COL32(0, 0, 0, 150));
    draw->AddImage(texture, ImVec2(0, top + 35 * scale), ImVec2(size.x, top + (35 + bar.h) * scale),
                   ImVec2(bar.u0, bar.v0), ImVec2(bar.u1, bar.v1));
    const auto& name = menu_skin.headings[static_cast<std::size_t>(heading())];
    if (name.w <= 0)
        return;
    const float left = std::max(0.0f, (size.x - 600 * scale) / 2), y = top + 45 * scale;
    draw->AddImage(texture, ImVec2(left, y), ImVec2(left + name.w * scale, y + name.h * scale),
                   ImVec2(name.u0, name.v0), ImVec2(name.u1, name.v1));
}

void ImGuiOverlay::draw_contents(const OverlayState& state, Actions& actions) {
    const float scale = update_ui_scale();
    const ImGuiIO& io = ImGui::GetIO();

    ImGui::NewFrame();

    if (state.show_menu && custom_menu_) {
        custom_menu_(scale);
        ImGui::Render();
        return;
    }

    if (state.dim_background) {
        ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize,
                                                      IM_COL32(0, 0, 0, 128));
    }

    if (state.show_fps)
        draw_fps_corner(scale, state.fps, state.speed);

    if (state.notice_key && !state.show_menu) {
        const auto text =
            state.notice_slot
                ? dream::i18n::format(state.notice_key, {std::to_string(state.notice_slot)})
                : dream::i18n::tr(state.notice_key);
        const auto* message = text.c_str();
        const auto size = ImGui::CalcTextSize(message);
        const float x = (io.DisplaySize.x - size.x) * 0.5f;
        const float y = io.DisplaySize.y * 0.87f - size.y * 0.5f;
        auto* draw = ImGui::GetForegroundDrawList();
        draw->AddRectFilled(ImVec2(x - 10 * scale, y - 5 * scale),
                            ImVec2(x + size.x + 10 * scale, y + size.y + 5 * scale),
                            IM_COL32(12, 6, 6, 230), 3 * scale);
        draw->AddText(ImVec2(x, y), IM_COL32_WHITE, message);
    }

    if (state.show_menu) {
        std::lock_guard lock(mutex_);
        if (menu_skin) {
            // The whole screen, like the Option pages: the heading is above, the lines below it.
            draw_backdrop(scale);
            const float w = std::min(kPageWide * scale, io.DisplaySize.x);
            ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - w) / 2,
                                           (io.DisplaySize.y - 480 * scale) / 2 + kPageTop * scale),
                                    ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(w, (474 - kPageTop) * scale), ImGuiCond_Always);
        } else {
            const float panel_w = std::min(400.0f * scale, io.DisplaySize.x * 0.94f);
            ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                                    ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(panel_w, 0.0f), ImGuiCond_Always);
            ImGui::SetNextWindowSizeConstraints(ImVec2(panel_w, 0.0f),
                                                ImVec2(panel_w, io.DisplaySize.y * 0.96f));
        }
        const bool answering = choices_ && choices_->answer >= 0;
        const Page drawing = choices_ && !answering ? Page::Choices : page_;
        const bool changed = last_drawn_page_ != drawing;
        // Separate windows let ImGui preserve the scroll offset of each page.
        char name[36];
        std::snprintf(name, sizeof name, "##ArcadeMenu%u", static_cast<unsigned>(drawing));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav |
            (menu_skin ? ImGuiWindowFlags_NoBackground : ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,
                            menu_skin ? 0.0f : ImGui::GetStyle().WindowBorderSize);
        const bool open = ImGui::Begin(name, nullptr, flags);
        ImGui::PopStyleVar();
        if (open) {
            last_drawn_page_ = drawing;
            nav().begin(is_capturing() || answering || reset_menu_input_, changed);
            switch (drawing) {
                case Page::Choices:
                    draw_choices(scale);
                    break;
                case Page::Main:
                    draw_main_page(actions, scale);
                    break;
                case Page::Input:
                    draw_input_page(scale);
                    break;
                case Page::SystemInput:
                    draw_system_input_page(actions, scale);
                    break;
                case Page::GameInput:
                    draw_game_input_page(actions, scale);
                    break;
                case Page::ComboList:
                    draw_combo_list_page(actions, scale);
                    break;
                case Page::ComboDetail:
                    draw_combo_detail_page(actions, scale);
                    break;
                case Page::Video:
                    draw_video_page(actions, scale);
                    break;
                case Page::Audio:
                    draw_audio_page(actions, scale);
                    break;
                case Page::Game:
                    draw_game_page(actions, scale);
                    break;
                case Page::Quit:
                    draw_centered_text(i18n::tr("menu.ask_quit"), kTitleCol);
                    draw_rule(scale);
                    if (nav().row("##quit_no", i18n::tr("patch.no"), scale))
                        actions.resume = true;
                    if (nav().row("##quit_yes", i18n::tr("patch.yes"), scale))
                        actions.quit = true;
                    break;
                case Page::Extra:
                    draw_extra_page(actions, scale);
                    break;
                case Page::Arcade:
                    draw_arcade_settings_page(actions, scale);
                    break;
                case Page::Cheats:
                    draw_cheats_page(actions, scale);
                    break;
                case Page::States:
                    draw_states_page(actions, scale);
                    break;
            }
            nav().end();
            if (answering)
                choices_.reset();
            if (actions.bindings_changed)
                save_config_toml();
        }
        ImGui::End();
    }

    ImGui::Render();
}

}  // namespace dream::render::ui
