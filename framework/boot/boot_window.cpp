#include "boot/boot_window.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <map>
#include <string>
#include <thread>
#include <utility>

#include "dream/log.h"
#include "dream/runtime/i18n.h"
#include "dream/runtime/stop_thread.h"
#include "dream/wide.h"

#include "boot/arcade_settings.h"
#include "boot/big_thread.h"
#include "boot/boot_video.h"
#include "boot/online.h"
#include "patches/patches.h"

namespace dream::boot {
namespace {

using Clock = std::chrono::steady_clock;

bool hidden_window() {
    static const bool hidden = std::getenv("DREAM_HIDDEN") != nullptr;
    return hidden;
}

std::string slot_label(const SlotInfo& info) {
    switch (info.kind) {
        case SlotInfo::Empty:
            return i18n::tr("state.blank");
        case SlotInfo::Saving:
            return i18n::tr("state.writing");
        case SlotInfo::Memory:
            return i18n::tr("state.memory");
        case SlotInfo::Unavailable:
            return i18n::tr("state.unavailable");
        case SlotInfo::Disk:
            break;
    }
    using namespace std::chrono;
    const auto modified = system_clock::now() +
                          duration_cast<system_clock::duration>(info.modified - file_clock::now());
    const auto time = system_clock::to_time_t(modified);
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &time) != 0)
#else
    if (!localtime_r(&time, &local))
#endif
        return i18n::tr("state.unavailable");
    char text[24]{};
    std::strftime(text, sizeof(text), "%m-%d  %H:%M", &local);
    return text;
}

// For tests: true once, at the frame the variable gives.
bool scripted(const char* variable, std::uint64_t frame) {
    static std::map<std::string, std::uint64_t> left = [] {
        std::map<std::string, std::uint64_t> all;
        for (const char* name :
             {"DREAM_SAVE_AT", "DREAM_LOAD_AT", "DREAM_CHOOSE_AT", "DREAM_MENU_AT"})
            if (const char* at = std::getenv(name))
                all[name] = std::strtoull(at, nullptr, 10);
        return all;
    }();
    const auto it = left.find(variable);
    if (it == left.end() || frame < it->second)
        return false;
    left.erase(it);
    return true;
}

// Between the window, which listens to a controller being set up, and the game, which shows it.
void share_setup(Live& live, bool menu_open) {
    auto& out = controller_setup;
    auto& window = live.window;
    window.offer_setup(out.offered && !menu_open);
    if (const int request = out.request.exchange(0); request == 1)
        window.begin_setup();
    else if (request == 2)
        window.end_setup();
    out.unknown = std::ranges::any_of(window.input_devices(), &input::DeviceInfo::raw);
    using Setup = render::Window::Setup;
    const auto state = window.setup();
    if (state == Setup::Running || state == Setup::Finished) {
        const auto& setup = window.pad_setup();
        for (unsigned i = 0; i < out.name.size(); ++i)
            out.name[i] = pack_text(std::string_view(setup.name())
                                        .substr(std::min<std::size_t>(setup.name().size(), 8 * i)));
        for (int i = 0; i < kSetupSteps; ++i)
            out.answers[static_cast<std::size_t>(i)] =
                pack_text(input::input_label(setup.answer(i)));
        out.step = setup.step();
        out.refused = setup.refused();
        int player = -1;
        for (int p = 0; p < 2; ++p)
            if (window.arcade_input().selected_device[static_cast<std::size_t>(p)] ==
                window.setup_device())
                player = p;
        out.player = player;
    }
    out.state = static_cast<SetupState>(state);
}

void report_times(const char* label, std::vector<double>& samples) {
    if (samples.empty())
        return;
    std::sort(samples.begin(), samples.end());
    std::printf("video bench %s: %zu samples, CPU ms p50 %.3f, p99 %.3f, max %.3f\n", label,
                samples.size(), samples[(samples.size() - 1) / 2],
                samples[(samples.size() - 1) * 99 / 100], samples.back());
}

}  // namespace

WindowExit run_window(Live& live, VideoQueue& video, SlotStore& slots, Patches& patches,
                      ArcadeSettings* arcade, WindowRunState& state,
                      const std::function<bool()>& run_guest,
                      const std::function<LobbyExit()>& open_lobby,
                      const std::function<LobbyExit()>& poll_online) {
    using render::ArcadeAction;
    using render::Control;
    enum Action : unsigned {
        Capture = 1,
        CancelCapture = 2,
        Bindings = 4,
        Resume = 8,
        Restart = 16,
        Quit = 32,
        RestartRenderer = 64,
        Lobby = 128
    };
    std::atomic<unsigned> actions{0};
    std::atomic<bool> guest_done{false};
    std::atomic<bool> video_failed{false};
    std::atomic<bool> menu_open{false};
    std::atomic<bool> refresh_slots{true};
    bool restart = false;
    bool restart_renderer = false;
    bool lobby = false;

    struct EventBridge {
        Live& live;
        const std::atomic<bool>& menu_open;
    } event_bridge{live, menu_open};
    auto device_revision = live.window.device_revision();
    if (live.imgui.sync_devices(live.window.input_devices()))
        live.window.set_arcade_input(live.imgui.take_arcade_input());
    if (const int mode = live.imgui.display().screen)
        live.window.set_screen_mode(mode);
    // A soft reset can end the previous run while its binding dialog is waiting.
    live.window.cancel_capture();
    live.window.set_escape_quits(false);  // it asks first
    const auto attach_events = [&] {
        live.window.set_event_callback(
            [](const void* ev, void* user) {
                const auto& bridge = *static_cast<EventBridge*>(user);
                if (bridge.menu_open.load())
                    bridge.live.imgui.enqueue_sdl_event(ev);
            },
            &event_bridge);
    };
    attach_events();

    unsigned keyboard_before = 0;
    const auto request_close = [&] {
        state.close_requested = true;
        video.close(true);
    };
    const auto post_actions = [&](const render::ui::ImGuiOverlay::Actions& act) {
        if (act.presentation_changed)
            live.update_presentation();
        if (act.video_filter)
            live.set_video_filter(*act.video_filter);
        if (act.screen_mode)
            display_step[kScreenSetting] =
                *act.screen_mode ? *act.screen_mode - display_now[kScreenSetting] : kToWindow;
        if (act.live_patch)
            patches.request_live_change(act.live_patch->first, act.live_patch->second);
        if (arcade && act.arcade_setting)
            arcade->request(*act.arcade_setting);
        unsigned pending = 0;
        if (act.select_slot) {
            if (!slots.select(act.select_slot)) {
                video.slot_notice(SlotNotice::SelectionFailed, 0);
            } else if (act.save_slot != act.load_slot) {
                if (video.request_slot(act.save_slot ? SlotRequest::Save : SlotRequest::Load,
                                       act.select_slot))
                    pending |= Resume;
            }
            refresh_slots = true;
        }
        if (act.request_capture)
            pending |= Capture;
        if (act.cancel_capture)
            pending |= CancelCapture;
        if (act.bindings_changed) {
            pending |= Bindings;
            refresh_slots = true;  // The interface language may have changed.
        }
        if (act.resume)
            pending |= Resume;
        if (act.patch_chosen)
            menu_chose = true;
        if (act.restart)
            pending |= Restart;
        if (act.restart_renderer)
            pending |= RestartRenderer;
        if (act.open_lobby)
            pending |= Lobby;
        if (act.quit)
            pending |= Quit;
        if (pending)
            actions.fetch_or(pending);
    };

    bool menu_paused = false;        // the game waits while the menu is open
    Clock::time_point menu_until{};  // for tests: when to close it again
    const auto set_menu_open = [&](bool open) {
        if (open)
            refresh_slots = true;
        if (open && !state.paused.exchange(true))
            menu_paused = true;
        else if (!open && std::exchange(menu_paused, false))
            state.paused = false;
        menu_open.store(open);
        video.notify();
    };

    std::vector<double> render_times, present_times;
    const auto measure = [&](std::uint64_t frame) {
        return live.stress.point == VideoStress::Point::Baseline && frame >= live.stress.first &&
               frame <= live.stress.last;
    };
    const bool on_window_thread = render::requires_window_thread(live.window.backend());
    Clock::time_point next_paused_present{};
    using Status = VideoQueue::TakeStatus;
    const auto process_video = [&](int timeout_ms) {
        VideoWork work;
        const auto status = video.take_or_timeout(work, timeout_ms);
        if (status == Status::Closed)
            return status;
        const bool reset = display_reset.exchange(false);
        const int filter = display_step[kFilterSetting].exchange(0),
                  wide = display_step[kWideSetting].exchange(0),
                  speed = display_step[kSpeedSetting].exchange(0),
                  stretch = display_step[kStretchSetting].exchange(0);
        if (reset || filter || wide || speed || stretch)
            post_actions(live.imgui.change_display(filter, wide & 1, speed, stretch & 1, reset));
        const auto notice = video.take_slot_notice();
        if (notice.kind != SlotNotice::None) {
            live.show_slot_notice(notice.kind, notice.number);
            refresh_slots = true;
        } else if (const auto completed = slots.poll(); completed.result != SlotResult::None) {
            auto kind = completed.number ? SlotNotice::DiskFailed : SlotNotice::SelectionFailed;
            if (completed.result == SlotResult::Saved)
                kind = SlotNotice::Saved;
            else if (completed.result == SlotResult::Upgraded)
                kind = SlotNotice::Upgraded;
            else if (completed.result == SlotResult::UpgradeFailed)
                kind = SlotNotice::UpgradeFailed;
            live.show_slot_notice(kind, completed.number);
            refresh_slots = true;
        }
        // Only touch file metadata on menu entry or when a slot changes.
        if (menu_open.load() && refresh_slots.exchange(false)) {
            std::array<std::string, kSlotCount> labels;
            for (unsigned i = 0; i < labels.size(); ++i) labels[i] = slot_label(slots.info(i + 1));
            live.imgui.sync_slots(slots.current(), labels);
        }
        if (status == Status::Work) {
            if (auto* job = std::get_if<VideoSlotJob>(&work)) {
                // Handle the barrier even while paused. A rejected readback must
                // leave the last successfully saved slot intact.
                SlotData frame;
                try {
                    frame = job->request == SlotRequest::Save
                                ? live.save_frame()
                                : live.reset_for_load(std::move(job->from_disk));
                } catch (const std::bad_alloc&) {
                    // Leave the previous slot intact and report failure.
                }
                // The decoded frame belongs to Live. Release the guest first so
                // it can restore the machine while the saved pixels are presented.
                const bool preview = frame && job->request == SlotRequest::Load &&
                                     live.have_frame && !state.paused.load();
                job->done.set_value(std::move(frame));
                if (preview)
                    post_actions(live.redraw(menu_open.load(), false));
            } else if (auto* draw = std::get_if<VideoRender>(&work)) {
                const bool sample = measure(draw->state.frame);
                const auto start = sample ? Clock::now() : Clock::time_point{};
                const bool result = live.render(*draw);
                video.recycle_stream(std::move(draw->stream));
                if (sample && result)
                    render_times.push_back(
                        std::chrono::duration<double, std::milli>(Clock::now() - start).count());
                if (draw->done)
                    draw->done->set_value(result);
            } else if (!state.paused.load()) {
                const auto& display = std::get<VideoState>(work);
                const bool sample = measure(display.frame);
                const auto start = sample ? Clock::now() : Clock::time_point{};
                const auto before = live.presented;
                const auto overlay_actions =
                    live.present(display, video.requests.exchange(0), menu_open.load());
                if (sample && live.presented != before)
                    present_times.push_back(
                        std::chrono::duration<double, std::milli>(Clock::now() - start).count());
                post_actions(overlay_actions);
            }
        }
        if (state.paused.load() && !state.close_requested.load()) {
            if (on_window_thread) {
                const auto now = Clock::now();
                if (now < next_paused_present)
                    return status;
                next_paused_present = now + std::chrono::milliseconds(16);
            }
            post_actions(live.redraw(menu_open.load(), true, video.requests.exchange(0)));
        }
        return status;
    };

    BigThread emulation;
    StopThread graphics;
    std::atomic<bool> graphics_idle{true};
    const auto start_graphics = [&] {
        if (!on_window_thread) {
            graphics_idle = false;
            graphics = StopThread([&](StopThread::Token stop) {
                try {
                    while (!stop.stop_requested() &&
                           process_video(state.paused.load() ? 16 : 50) != Status::Closed) {
                    }
                } catch (const std::exception& error) {
                    DREAM_LOG_ERROR(Video, "Graphics worker failed");
                    std::fprintf(stderr, "graphics thread: %s\n", error.what());
                    video_failed = true;
                    request_close();
                } catch (...) {
                    video_failed = true;
                    request_close();
                }
                graphics_idle = true;
            });
        }
    };
    try {
        start_graphics();
        state.pacing_start = std::chrono::steady_clock::now();
        emulation = BigThread([&] {
            video.close(run_guest());
            guest_done = true;
        });

        while (!guest_done.load() && !state.close_requested.load()) {
            const unsigned pending =
                actions.exchange(0) | (request_quit.exchange(false) ? unsigned{Quit} : 0u);
            if (pending & (Restart | RestartRenderer | Quit)) {
                restart = (pending & Restart) != 0;
                restart_renderer = (pending & RestartRenderer) != 0;
                request_close();
                break;
            }
            if (pending & Lobby) {
                // Drain synchronous guest work before handing the same renderer
                // and ImGui context to the modal lobby on the event thread.
                const bool was_paused = state.paused.exchange(true);
                const auto wait_for = [&](const std::atomic<bool>& done) {
                    while (!done.load()) {
                        if (guest_done || state.close_requested || !live.window.poll(false))
                            return false;
                        if (on_window_thread)
                            process_video(0);
                        render::sleep_precise_ns(1'000'000);
                    }
                    return !guest_done && !state.close_requested;
                };
                if (!wait_for(state.guest_paused)) {
                    request_close();
                    break;
                }
                if (graphics.joinable()) {
                    graphics.request_stop();
                    if (!wait_for(graphics_idle)) {
                        request_close();
                        break;
                    }
                    graphics.join();
                }
                actions.store(0);
                const auto choice = open_lobby();
                if (choice != LobbyExit::Resume) {
                    lobby = choice == LobbyExit::Start;
                    request_close();
                    break;
                }
                attach_events();
                state.paused = was_paused;
                set_menu_open(false);
                live.fps_mark = {};
                start_graphics();
                continue;
            }
            if (pending & Resume)
                set_menu_open(false);
            if (pending & CancelCapture)
                live.window.cancel_capture();
            if ((pending & Capture) && live.imgui.capture_pending())
                live.window.begin_capture(live.imgui.capture_device());
            if (const int by = display_step[kScreenSetting].exchange(0)) {
                const int mode = by == kToWindow ? 0 : (display_now[kScreenSetting] + by + 3) % 3;
                live.window.set_screen_mode(mode);
                live.imgui.set_screen_mode(mode);
            }
            if (wide_asked != live.wide_answered)
                live.update_presentation();
            const auto display = live.imgui.display();
            display_now[kFilterSetting] = static_cast<int>(display.filter);
            // F11 changes the window without changing the setting.
            display_now[kScreenSetting] =
                hidden_window() ? display.screen : live.window.screen_mode();
            display_now[kWideSetting] = display.wide;
            display_now[kSpeedSetting] = display.speed;
            display_now[kStretchSetting] = display.stretch;
            for (std::size_t i = 0; i < live.shown_patches.size(); ++i) {
                const auto key = live.shown_patches[i];
                if (const int by = display_step[kPatchSetting + i].exchange(0))
                    live.imgui.turn_patch(key, by);
                display_now[kPatchSetting + i] = live.imgui.patch_choice(key);
            }
            const unsigned wanted_keyboard = want_keyboard;
            const unsigned keyboard_changed = own_buttons ? wanted_keyboard ^ keyboard_before : 0u;
            if (own_buttons)
                keyboard_before = wanted_keyboard;
            for (unsigned p = 0; p < 2; ++p) {
                // Said again only when the game changes its mind: the settings page has a say too.
                if (keyboard_changed >> p & 1) {
                    live.imgui.use_keyboard(static_cast<int>(p), wanted_keyboard >> p & 1);
                    live.window.set_arcade_input(live.imgui.take_arcade_input());
                }
            }
            live.use_game_controls();
            share_setup(live, menu_open.load());
            live.window.set_typing(online.typing && !menu_open.load());
            if (const auto typed = live.window.take_typed(); !typed.empty())
                online.type(typed);
            if (poll_online() == LobbyExit::Start) {
                lobby = true;
                request_close();
                break;
            }
            if (!live.window.poll(menu_open.load())) {
                request_close();
                break;
            }
            if (device_revision != live.window.device_revision()) {
                device_revision = live.window.device_revision();
                if (live.imgui.sync_devices(live.window.input_devices()))
                    live.window.set_arcade_input(live.imgui.take_arcade_input());
            }
            render::Binding cap{};
            bool cap_cancelled = false;
            const bool captured = live.window.take_capture(cap, cap_cancelled);
            if (captured)
                live.imgui.finish_capture(cap, cap_cancelled);
            if ((pending & Bindings) || (captured && !cap_cancelled)) {
                live.window.set_arcade_input(live.imgui.take_arcade_input());
                if (!live.bindings_path.empty())
                    live.save_arcade_input();
            }

            const bool capturing =
                captured || live.window.capturing() || live.imgui.capture_pending();
            if (!capturing && !menu_paused && live.window.arcade_pressed(ArcadeAction::SysPause)) {
                state.paused.store(!state.paused.load());
                video.notify();
            }
            if (scripted("DREAM_CHOOSE_AT", live.guest_frame)) {  // as the menu's "Restart?"
                menu_chose = true;
                actions.fetch_or(Restart);
            }
            if (scripted("DREAM_MENU_AT", live.guest_frame)) {  // the menu, for a second
                std::fprintf(stderr, "menu opened at frame %llu\n", dream::wide(live.guest_frame));
                live.imgui.reopen_menu();
                set_menu_open(true);
                // A line of it turned: "level=4".
                if (const std::string_view set =
                        std::getenv("DREAM_MENU_SET") ? std::getenv("DREAM_MENU_SET") : "";
                    set.find('=') != set.npos)
                    patches.request_live_change(set.substr(0, set.find('=')),
                                                std::atoi(set.data() + set.find('=') + 1));
                menu_until = Clock::now() + std::chrono::seconds(1);
            } else if (menu_until != Clock::time_point{} && Clock::now() > menu_until) {
                std::fprintf(stderr, "menu closed at frame %llu\n", dream::wide(live.guest_frame));
                menu_until = {};
                set_menu_open(false);
            }
            if (!capturing && !menu_open.load()) {
                const bool previous = live.window.arcade_pressed(ArcadeAction::SysSlotPrevious);
                const bool next = live.window.arcade_pressed(ArcadeAction::SysSlotNext);
                if (previous != next) {
                    const auto number = adjacent_slot(slots.current(), next);
                    if (slots.select(number))
                        video.slot_notice(SlotNotice::Selected, number);
                    else
                        video.slot_notice(SlotNotice::SelectionFailed, 0);
                }
                const bool save = live.window.pressed(Control::QuickSave) ||
                                  scripted("DREAM_SAVE_AT", live.guest_frame);
                const bool load = live.window.pressed(Control::QuickLoad) ||
                                  scripted("DREAM_LOAD_AT", live.guest_frame);
                if (save != load)
                    video.request_slot(save ? SlotRequest::Save : SlotRequest::Load,
                                       slots.current());
            }
            const bool asked = request_controls.exchange(false) && !menu_open.load();
            if (!capturing && (asked || live.window.arcade_pressed(ArcadeAction::SysMenu) ||
                               live.window.pad_menu_pressed())) {
                const bool open = !menu_open.load();
                if (open)
                    live.imgui.reopen_menu();
                if (asked)
                    live.imgui.show_controls();
                set_menu_open(open);
            } else if (!menu_open.load() && !capturing && !online.typing &&
                       live.window.pressed(Control::Back)) {
                live.imgui.ask_quit();
                set_menu_open(true);
            } else if (menu_open.load() && !capturing && live.window.pressed(Control::Back)) {
                if (!live.imgui.handle_back())
                    set_menu_open(false);
                else
                    video.notify();
            }

            if (!capturing) {
                if (live.window.arcade_pressed(ArcadeAction::SysToggleFps))
                    video.requests.fetch_xor(VideoQueue::ToggleFps);
                if (live.window.arcade_pressed(ArcadeAction::SysScreenshot))
                    video.requests.fetch_or(VideoQueue::Screenshot);
                if (live.window.pressed(Control::Capture))
                    video.requests.fetch_or(VideoQueue::Capture);
            }
            if (!state.paused.load()) {
                maple::ControllerState input1, input2;
                bool coin1 = false, coin2 = false;
                if (!menu_open.load())
                    live.read_controls(input1, input2, coin1, coin2);
                video.publish_input(input1, input2, coin1, coin2);
            }
            bool did_work = false;
            if (on_window_thread) {
                // Bound each batch so the event loop stays responsive under heavy load.
                for (unsigned i = 0; i < 4; ++i) {
                    if (process_video(0) != Status::Work)
                        break;
                    did_work = true;
                }
            }
            // Keep SDL polling independent of guest pacing and avoid an idle spin.
            if (!did_work)
                render::sleep_precise_ns(1'000'000);
        }
        if (on_window_thread && !state.close_requested.load()) {
            while (process_video(0) == Status::Work) {
            }
        }
    } catch (const std::exception& e) {
        DREAM_LOG_ERROR(Video, "Window event loop failed");
        std::fprintf(stderr, "window thread: %s\n", e.what());
        video_failed = true;
        request_close();
    }

    state.paused.store(false);
    live.window.set_event_callback(nullptr, nullptr);
    if (emulation.joinable())
        emulation.join();
    if (graphics.joinable())
        graphics.join();
    report_times("draw", render_times);
    report_times("present", present_times);
    if (video_failed.load())
        return WindowExit::Failed;
    if (lobby)
        return WindowExit::Lobby;
    if (restart_renderer)
        return WindowExit::RestartRenderer;
    if (restart)
        return WindowExit::Restart;
    return state.close_requested.load() ? WindowExit::Closed : WindowExit::GuestStopped;
}

}  // namespace dream::boot
