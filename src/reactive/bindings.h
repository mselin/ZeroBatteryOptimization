/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// Ties widgets to subjects, so that a widget follows a value and the code that sets the value never names
// the widget. The subjects are in subjects.h; the view calls these functions while it builds a screen.
//
// There are three groups, in this order:
//   - two bindings of the template's own: a widget takes its colours from the dark-mode subject
//     (bind_theme), and a label shows one of two texts for a yes or no (bind_bool_text);
//   - observers with a callback of the caller's, for what no ready binding covers (observe, observe_obj,
//     observe_target);
//   - LVGL's ready bindings under one naming: a widget's value, flag, state or style follows a subject
//     (bind_...), and an event on a widget changes a subject (on_event_...).
//
// Every function comes twice: for LVGL's own lv_subject_t*, and for a Subject, which is passed on to the
// first. A null widget or subject makes a function do nothing, and return null where it returns anything.
//
// LVGL calls an observer once when it is added, so a bound widget shows the value that is there now. An
// observer that names a widget ends with the widget. One from observe() or observe_target() stays until the
// subject ends or the caller removes it with lv_observer_remove().
//
// This module comes from the CardputerZero app template, and its code is the template's. The app uses
// bind_theme; the other bindings are the rest of the template's kit.

#pragma once

#include "subjects.h"

#include "lvgl.h"

namespace reactive {

// How bind_flag and bind_state compare the subject's value with the value they are given.
enum class Compare {
    Equal,
    NotEqual,
    Greater,
    GreaterOrEqual,
    Less,
    LessOrEqual,
};

// What a widget is on the screen, which decides what bind_theme gives it: a screen, a surface and a bar are
// square boxes filled with their own colour, the bar with a border; a button has rounded corners, a border
// and padding; text gets only the text colour.
enum class ThemeRole {
    Screen,
    Surface,
    Bar,
    Button,
    Text,
};

// The template's own bindings. bind_bool_text keeps the two texts as pointers and does not copy them, so
// they have to outlive the label, as string literals do.
void bind_theme(lv_obj_t* obj, lv_subject_t* dark_mode_subject, ThemeRole role);
void bind_theme(lv_obj_t* obj, Subject& dark_mode_subject, ThemeRole role);

void bind_bool_text(lv_obj_t* label,
                    lv_subject_t* bool_subject,
                    const char* false_text,
                    const char* true_text);
void bind_bool_text(lv_obj_t* label,
                    Subject& bool_subject,
                    const char* false_text,
                    const char* true_text);

// Observers with the caller's callback. observe_obj ties the observer to a widget, which the callback reads
// with lv_observer_get_target_obj(). observe_target carries any pointer as the target instead.
lv_observer_t* observe(lv_subject_t* subject, lv_observer_cb_t callback, void* user_data = nullptr);
lv_observer_t* observe(Subject& subject, lv_observer_cb_t callback, void* user_data = nullptr);
lv_observer_t* observe_obj(lv_obj_t* obj,
                           lv_subject_t* subject,
                           lv_observer_cb_t callback,
                           void* user_data = nullptr);
lv_observer_t* observe_obj(lv_obj_t* obj,
                           Subject& subject,
                           lv_observer_cb_t callback,
                           void* user_data = nullptr);
lv_observer_t* observe_target(lv_subject_t* subject,
                              lv_observer_cb_t callback,
                              void* target,
                              void* user_data = nullptr);
lv_observer_t* observe_target(Subject& subject,
                              lv_observer_cb_t callback,
                              void* target,
                              void* user_data = nullptr);

// A widget's value follows a subject. A label takes a printf-like format with one specifier, or none to show
// the value as it is. bind_checked also works the other way: checking the widget sets the subject.
lv_observer_t* bind_label_text(lv_obj_t* label, lv_subject_t* subject, const char* format = nullptr);
lv_observer_t* bind_label_text(lv_obj_t* label, Subject& subject, const char* format = nullptr);
lv_observer_t* bind_slider_value(lv_obj_t* slider, lv_subject_t* subject);
lv_observer_t* bind_slider_value(lv_obj_t* slider, Subject& subject);
lv_observer_t* bind_arc_value(lv_obj_t* arc, lv_subject_t* subject);
lv_observer_t* bind_arc_value(lv_obj_t* arc, Subject& subject);
lv_observer_t* bind_bar_value(lv_obj_t* bar, lv_subject_t* subject);
lv_observer_t* bind_bar_value(lv_obj_t* bar, Subject& subject);
lv_observer_t* bind_dropdown_value(lv_obj_t* dropdown, lv_subject_t* subject);
lv_observer_t* bind_dropdown_value(lv_obj_t* dropdown, Subject& subject);
lv_observer_t* bind_roller_value(lv_obj_t* roller, lv_subject_t* subject);
lv_observer_t* bind_roller_value(lv_obj_t* roller, Subject& subject);
lv_observer_t* bind_spinbox_value(lv_obj_t* spinbox, lv_subject_t* subject);
lv_observer_t* bind_spinbox_value(lv_obj_t* spinbox, Subject& subject);
lv_observer_t* bind_image_src(lv_obj_t* image, lv_subject_t* subject);
lv_observer_t* bind_image_src(lv_obj_t* image, Subject& subject);
lv_observer_t* bind_checked(lv_obj_t* obj, lv_subject_t* subject);
lv_observer_t* bind_checked(lv_obj_t* obj, Subject& subject);

// A widget's flag, state or style follows a subject. The flag or the state is set while the
// comparison with ref_value holds and cleared while it does not; the style applies while the subject equals
// ref_value. bind_style_prop gives a style property the subject's value itself.
lv_observer_t* bind_flag(lv_obj_t* obj,
                         lv_subject_t* subject,
                         lv_obj_flag_t flag,
                         int32_t ref_value,
                         Compare compare = Compare::Equal);
lv_observer_t* bind_flag(lv_obj_t* obj,
                         Subject& subject,
                         lv_obj_flag_t flag,
                         int32_t ref_value,
                         Compare compare = Compare::Equal);
lv_observer_t* bind_state(lv_obj_t* obj,
                          lv_subject_t* subject,
                          lv_state_t state,
                          int32_t ref_value,
                          Compare compare = Compare::Equal);
lv_observer_t* bind_state(lv_obj_t* obj,
                          Subject& subject,
                          lv_state_t state,
                          int32_t ref_value,
                          Compare compare = Compare::Equal);
lv_observer_t* bind_style(lv_obj_t* obj,
                          const lv_style_t* style,
                          lv_style_selector_t selector,
                          lv_subject_t* subject,
                          int32_t ref_value);
lv_observer_t* bind_style(lv_obj_t* obj,
                          const lv_style_t* style,
                          lv_style_selector_t selector,
                          Subject& subject,
                          int32_t ref_value);
lv_observer_t* bind_style_prop(lv_obj_t* obj,
                               lv_style_prop_t prop,
                               lv_style_selector_t selector,
                               lv_subject_t* subject);
lv_observer_t* bind_style_prop(lv_obj_t* obj,
                               lv_style_prop_t prop,
                               lv_style_selector_t selector,
                               Subject& subject);

// An event on a widget changes a subject: sets it to a fixed value, switches it between 0 and 1, or adds a
// step to it.
void on_event_set(lv_obj_t* obj, lv_subject_t* subject, lv_event_code_t trigger, int32_t value);
void on_event_set(lv_obj_t* obj, Subject& subject, lv_event_code_t trigger, int32_t value);
#if LV_USE_FLOAT
void on_event_set(lv_obj_t* obj, lv_subject_t* subject, lv_event_code_t trigger, float value);
void on_event_set(lv_obj_t* obj, Subject& subject, lv_event_code_t trigger, float value);
#endif
void on_event_set_string(lv_obj_t* obj, lv_subject_t* subject, lv_event_code_t trigger, const char* value);
void on_event_set_string(lv_obj_t* obj, Subject& subject, lv_event_code_t trigger, const char* value);
void on_event_toggle(lv_obj_t* obj, lv_subject_t* subject, lv_event_code_t trigger);
void on_event_toggle(lv_obj_t* obj, Subject& subject, lv_event_code_t trigger);
lv_subject_increment_dsc_t* on_event_increment(lv_obj_t* obj,
                                               lv_subject_t* subject,
                                               lv_event_code_t trigger,
                                               int32_t step);
lv_subject_increment_dsc_t* on_event_increment(lv_obj_t* obj,
                                               Subject& subject,
                                               lv_event_code_t trigger,
                                               int32_t step);

} // namespace reactive
