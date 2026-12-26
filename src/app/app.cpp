/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// The application. Application::run() puts the parts together, runs LVGL's
// loop until the user quits, and returns the exit code. It is the only thing
// that main.cpp calls.
//
// run() starts the parts in the order they need each other: the assets and
// the saved theme, the display with its keyboard, the two view models, the
// screen manager, which loads the first page, and last the key controller.
// What run() needs stands above it in that same order.
//
// The key controller is where every key press arrives. Whatever lies on top
// gets the key: an open confirm dialog, then the open help, then ESC, then
// the page. Only a key that the page does not use reaches the keys that work
// on every page.
//
// The desktop build (USE_DESKTOP) draws into the simulator's window. The
// device build draws through DRM or the framebuffer.
//
// This module comes from the CardputerZero app template. The key controller
// and the handling of the sets file are this app's.

#include "app.h"

#include "application_config.h"
#include "asset_manager.h"
#include "help_popup.h"
#include "key_map.h"
#include "logger.h"
#include "linux_input.h"
#include "screenshot_service.h"
#include "screen_manager.h"
#include "base_viewmodel.h"
#include "confirm_dialog.h"
#include "power_viewmodel.h"
#include "sets_screen.h"
#include "theme.h"
#include "toast.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

#if USE_DESKTOP
#include "desktop_simulator_frame.h"
#endif

#if !USE_DESKTOP
#if APP_USE_DRM
#include "src/drivers/display/drm/lv_linux_drm.h"
#else
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif
#endif

#ifndef APP_FRAMEBUFFER_DEVICE
#define APP_FRAMEBUFFER_DEVICE "/dev/fb0"
#endif

#ifndef APP_DRM_DEVICE
#define APP_DRM_DEVICE "/dev/dri/card0"
#endif

#ifndef APP_DRM_CONNECTOR_ID
#define APP_DRM_CONNECTOR_ID -1
#endif

#ifndef APP_CONFIG_FILE
#define APP_CONFIG_FILE "zero-battery-opt.conf"
#endif

namespace app {
namespace {

// Upper bound for one main-loop sleep; keeps key presses responsive.
[[maybe_unused]] constexpr uint32_t kMaxIdleSleepMs = 30;

// The saved setting is the theme. It is read from the user's own file when
// there is one, else from the file the build names (APP_CONFIG_FILE), and
// written to the user's file whenever the theme is switched.
//
// What the observer needs for that: where to write, and the value it wrote
// last, so that only a change is saved.
struct DarkModePersistence {
    std::string config_path;
    bool last_dark_mode;
};

// On the device the user's file is under XDG_CONFIG_HOME, or under ~/.config.
// The desktop build writes to the file the build names.
std::string writable_config_path() {
#if USE_DESKTOP
    return APP_CONFIG_FILE;
#else
    if (const char* xdg_config_home = std::getenv("XDG_CONFIG_HOME")) {
        const std::filesystem::path root(xdg_config_home);
        if (!root.empty() && root.is_absolute()) {
            return (root / "zero-battery-opt" / "zero-battery-opt.conf").string();
        }
    }
    if (const char* home = std::getenv("HOME")) {
        const std::filesystem::path root(home);
        if (!root.empty() && root.is_absolute()) {
            return (root / ".config" / "zero-battery-opt" / "zero-battery-opt.conf").string();
        }
    }
    return APP_CONFIG_FILE;
#endif
}

void persist_dark_mode_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* persistence = static_cast<DarkModePersistence*>(lv_observer_get_user_data(observer));
    if (!persistence) {
        return;
    }
    const bool dark_mode = lv_subject_get_int(subject) != 0;
    if (dark_mode == persistence->last_dark_mode) {
        return;
    }
    persistence->last_dark_mode = dark_mode;

    ApplicationConfig config;
    config.dark_mode = dark_mode;
    std::string error;
    if (save_application_config(persistence->config_path, config, error)) {
        LOG_INFO("saved config: {} (dark_mode={})",
                 persistence->config_path,
                 config.dark_mode ? "yes" : "no");
    } else {
        LOG_WARN("failed to save config {}: {}", persistence->config_path, error);
    }
}

#if !USE_DESKTOP
// The device's display: DRM when the build asks for it (APP_USE_DRM), else the
// framebuffer. The keyboard is attached here too. The simulator's window
// brings its own keys, so the desktop build has no use for this.
lv_display_t* init_device_display() {
#if APP_USE_DRM
    auto* display = lv_linux_drm_create();
    if (!display) {
        return nullptr;
    }

    if (lv_linux_drm_set_file(display, APP_DRM_DEVICE, APP_DRM_CONNECTOR_ID) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }

    platform::init_key_input(display);
    return display;
#else
    auto* display = lv_linux_fbdev_create();
    if (!display) {
        return nullptr;
    }

    if (lv_linux_fbdev_set_file(display, APP_FRAMEBUFFER_DEVICE) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }

    platform::init_key_input(display);
    return display;
#endif
}
#endif

// The custom sets are kept beside the user's settings file on the device. The
// desktop build keeps them in the temporary directory, or in the file that
// ZBO_SETS_FILE names.
std::string sets_file_path(const std::string& user_config_path) {
#if USE_DESKTOP
    if (const char* override_path = std::getenv("ZBO_SETS_FILE")) {
        return override_path;
    }
    std::error_code error;
    const auto temp = std::filesystem::temp_directory_path(error);
    return ((error ? std::filesystem::path(".") : temp) / "zbo-sets.conf").string();
#else
    return (std::filesystem::path(user_config_path).parent_path() / "sets.conf").string();
#endif
}

// The view models do not know the widgets, so a notice's tone becomes the
// toast's tone here.
view::widgets::ToastTone toast_tone(viewmodel::NoticeTone tone) {
    switch (tone) {
        case viewmodel::NoticeTone::Success:
            return view::widgets::ToastTone::Success;
        case viewmodel::NoticeTone::Warning:
            return view::widgets::ToastTone::Warning;
        case viewmodel::NoticeTone::Error:
            return view::widgets::ToastTone::Error;
        case viewmodel::NoticeTone::Info:
        default:
            return view::widgets::ToastTone::Default;
    }
}

// Global keys, dialogs and routing of everything else to the visible screen.
//
// The controller registers itself with the input layer for every key press
// and release. It owns the three widgets that lie above all pages: the toast,
// the help popup and the confirm dialog. The power view model shows its
// notices and asks its questions through them (set_ui_hooks).
class KeyController {
public:
    KeyController(viewmodel::BaseViewModel& view_model,
                  viewmodel::PowerViewModel& power,
                  ScreenManager& screens,
                  AssetManager& assets)
        : view_model_(view_model),
          power_(power),
          screens_(screens),
          toast_(std::make_unique<view::widgets::Toast>(lv_layer_top(), view_model, assets)),
          help_popup_(std::make_unique<view::widgets::HelpPopup>(lv_layer_top(), view_model, assets)),
          confirm_(std::make_unique<view::widgets::ConfirmDialog>(lv_layer_top(), view_model, assets)) {
        toast_->build();
        help_popup_->build();
        confirm_->build();
        power_.set_ui_hooks(
            [this](const std::string& message, viewmodel::NoticeTone tone) {
                toast_->show(message, toast_tone(tone),
                             tone == viewmodel::NoticeTone::Error ? 4500 : 2200);
            },
            [this](const std::string& title, const std::string& body, std::function<void()> action) {
                toast_->hide();
                confirm_->show(title, body, std::move(action));
            });
        platform::set_global_key_listener(global_key_listener, this);
        platform::set_key_release_listener(key_release_listener, this);
    }

    ~KeyController() {
        platform::clear_key_release_listener(key_release_listener, this);
        platform::clear_global_key_listener(global_key_listener, this);
        power_.set_ui_hooks(nullptr, nullptr);
    }

private:
    // How the input layer reaches the controller: it takes plain functions.
    static bool global_key_listener(uint32_t key, const char*, bool long_pressed, void* user_data) {
        auto* controller = static_cast<KeyController*>(user_data);
        return controller && controller->handle_key(key, long_pressed);
    }

    static void key_release_listener(uint32_t key, const char*, void* user_data) {
        auto* controller = static_cast<KeyController*>(user_data);
        if (controller) {
            controller->handle_release(key);
        }
    }

    // A key press. First what holds whatever is open: any key but ESC ends an
    // ESC hold, and Print takes a screenshot. Then whatever lies on top gets
    // the key, and keeps the keys it does not use from what lies below: the
    // confirm dialog, the help popup, ESC, and then the page. A key the page
    // does not use goes to the keys that work on every page.
    //
    // Always returns true: this app has no focusable widgets to navigate.
    bool handle_key(uint32_t raw_key, bool long_pressed) {
        const uint32_t key = normalise_key(raw_key);

        if (key != LV_KEY_ESC) {
            cancel_escape();
        }

        if (key == platform::kKeyPrintScreen) {
            if (!long_pressed) {
                take_screenshot();
            }
            return true;
        }

        if (confirm_->visible()) {
            if (!long_pressed && key == LV_KEY_ENTER) {
                confirm_->accept();
            }
            else if (!long_pressed && key == LV_KEY_ESC) {
                confirm_->hide();
            }
            return true;
        }

        if (help_popup_->visible()) {
            if (!long_pressed && (key == LV_KEY_ESC || key == 'h' || key == '8' ||
                                  key == platform::kKeyHelp || key == LV_KEY_ENTER)) {
                help_popup_->hide();
            }
            return true;
        }

        if (key == LV_KEY_ESC) {
            handle_escape(long_pressed);
            return true;
        }
        if (long_pressed) {
            return true;
        }
        if (key == platform::kKeyHelp) {
            return handle_global('h');
        }
        if (!screens_.dispatch_key(key)) {
            handle_global(key);
        }
        return true;
    }

    // Any other key ends an ESC hold. Without this, ESC held + another key
    // left the "Hold ESC to exit" toast up and the exit armed, because the
    // input layer tracks one held key and ESC's own release no longer counts.
    void cancel_escape() {
        if (!escape_down_) {
            return;
        }
        if (exit_armed_) {
            toast_->hide();
        }
        escape_down_ = false;
        exit_armed_ = false;
    }

    void take_screenshot() {
        const auto result = platform::screenshot::capture_active_screen();
        if (result.success) {
            LOG_INFO("screenshot saved: {}", result.path);
            toast_->show_highlighted("Saved to ", result.path, "",
                                     view::widgets::ToastTone::Success, 5200, true);
        } else {
            LOG_WARN("screenshot failed: {}", result.error);
            toast_->show("Screenshot failed: " + result.error,
                         view::widgets::ToastTone::Error, 3200);
        }
    }

    // On the Status page ESC leaves the app: the press says how, and holding
    // it quits. On any other page the press only notes that ESC is down, and
    // the release goes back to the Status page.
    void handle_escape(bool long_pressed) {
        if (long_pressed) {
            if (exit_armed_) {
                toast_->hide();
                view_model_.request_quit();
            }
            return;
        }
        escape_down_ = true;
        exit_armed_ = view_model_.current_page() == model::AppPage::Dashboard;
        if (exit_armed_) {
            toast_->show_persistent_highlighted("Hold ", "ESC", " to exit",
                                                view::widgets::ToastTone::Warning);
        }
    }

    // Only ESC has something left to do when it is released.
    void handle_release(uint32_t key) {
        if (key != LV_KEY_ESC || !escape_down_) {
            return;
        }
        if (exit_armed_) {
            toast_->hide();
        }
        else {
            view_model_.show_page(model::AppPage::Dashboard);
        }
        escape_down_ = false;
        exit_armed_ = false;
    }

    // The keys that work on every page. True when the key was one of them.
    bool handle_global(uint32_t key) {
        // Keys 4 to 7 sit under the five labels of the bottom bar.
        if (key >= '4' && key <= '7') {
            view_model_.show_page(static_cast<model::AppPage>(key - '4'));
            return true;
        }
        if (key >= '0' && key <= '9' && key != '8') {
            const int index = power_.model().set_for_key(static_cast<char>(key));
            if (index >= 0) {
                screen::SetsScreen::request_set(power_, static_cast<std::size_t>(index));
            }
            return true;
        }
        switch (key) {
        case 'r':
            screen::SetsScreen::request_restore(power_);
            return true;
        case 'b':
            screen::SetsScreen::request_autostart(power_);
            return true;
        case 't':
            view_model_.toggle_dark_mode();
            return true;
        case '8':
        case 'h':
            toast_->hide();
            help_popup_->show(view_model_.current_page());
            return true;
        default:
            return false;
        }
    }

    viewmodel::BaseViewModel& view_model_;
    viewmodel::PowerViewModel& power_;
    ScreenManager& screens_;
    std::unique_ptr<view::widgets::Toast> toast_;
    std::unique_ptr<view::widgets::HelpPopup> help_popup_;
    std::unique_ptr<view::widgets::ConfirmDialog> confirm_;
    bool escape_down_{false};
    bool exit_armed_{false};
};

// Ends the loop in run() when the base view model asks to quit.
void quit_requested_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* running = static_cast<bool*>(lv_observer_get_user_data(observer));
    if (running && lv_subject_get_int(subject)) {
        *running = false;
    }
}

} // namespace

// Start-up in the order the parts need each other, then the loop. The parts
// are locals of this function, so they are taken down in the reverse order
// when it returns: the key controller first, then the screens, then the view
// models.
int Application::run() {
    logger::Logger::init();
    logger::Logger::set_tag("zbo");

    lv_init();

    AssetManager assets;
    for (const auto& root : assets.roots()) {
        LOG_INFO("asset root: {}", root.string());
    }

    viewmodel::BaseViewModel view_model;
    const std::string user_config_path = writable_config_path();
    std::string loaded_config_path = APP_CONFIG_FILE;
    if (user_config_path != APP_CONFIG_FILE) {
        std::error_code filesystem_error;
        if (std::filesystem::is_regular_file(user_config_path, filesystem_error)) {
            loaded_config_path = user_config_path;
        }
    }

    ApplicationConfig config;
    std::string config_error;
    if (load_application_config(loaded_config_path, config, config_error)) {
        view_model.set_dark_mode(config.dark_mode);
        LOG_INFO("loaded config: {} (dark_mode={})",
                 loaded_config_path,
                 config.dark_mode ? "yes" : "no");
    } else {
        LOG_WARN("failed to load config {}: {}; using defaults", loaded_config_path, config_error);
    }

#if USE_DESKTOP
    DesktopSimulatorFrame simulator_frame(assets);
    auto* display = simulator_frame.display();
#else
    auto* display = init_device_display();
#endif
    if (!display) {
        LOG_ERROR("failed to initialize display");
        return 1;
    }

    auto* standard_font = assets.load_standard_font(14);
    view::apply_lvgl_theme(display,
                           view_model.is_dark_mode(),
                           standard_font ? standard_font : LV_FONT_DEFAULT);

#if USE_DESKTOP
    simulator_frame.bind_dark_mode(view_model.dark_mode_subject());
#endif

    viewmodel::PowerViewModel power(sets_file_path(user_config_path));
    ScreenManager screen_manager(view_model, power, assets);
    screen_manager.start();
    KeyController keys(view_model, power, screen_manager, assets);
    power.refresh_status();

    DarkModePersistence dark_mode_persistence{user_config_path, view_model.is_dark_mode()};
    auto* dark_mode_observer = lv_subject_add_observer(view_model.dark_mode_subject(),
                                                        persist_dark_mode_observer,
                                                        &dark_mode_persistence);

    bool running = true;
    auto* quit_observer = lv_subject_add_observer(view_model.quit_requested_subject(),
                                                  quit_requested_observer,
                                                  &running);

    LOG_INFO("LVGL app started at {}x{}", lv_display_get_horizontal_resolution(display),
             lv_display_get_vertical_resolution(display));
    while (running
#if USE_DESKTOP
           && simulator_frame.process_events()
#endif
    ) {
        const uint32_t idle_ms = lv_timer_handler();
#if USE_DESKTOP
        (void)idle_ms;
        lv_delay_ms(5);
#else
        // Really sleep until the next LVGL timer is due. lv_delay_ms() has no
        // delay callback on the device and would spin a core, which is the
        // last thing a battery tool should do.
        std::this_thread::sleep_for(
            std::chrono::milliseconds(std::clamp<uint32_t>(idle_ms, 1, kMaxIdleSleepMs)));
#endif
    }

    if (quit_observer) {
        lv_observer_remove(quit_observer);
    }
    if (dark_mode_observer) {
        lv_observer_remove(dark_mode_observer);
    }

    return 0;
}

} // namespace app
