/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// Values that tell the screen when they change.
//
// LVGL calls such a value a Subject: it holds one value, and every Observer added to it is called when the
// value changes. LVGL's own type, lv_subject_t, is a C struct. It has to be initialised with the function for
// its kind, read and written with the functions of that same kind, and deinitialised by hand. The classes
// here wrap it, so that the kind is in the C++ type and the lifetime is the object's: the constructor
// initialises, and the destructor removes every observer.
//
// The view models own the subjects (src/viewmodel), and the view ties widgets to them with the functions in
// bindings.h. A widget then repaints because a value changed, and a view model never names a widget.
//
// Read Subject first, the part every kind shares, and then the kinds: whole number, yes or no, decimal
// number, text, pointer, colour, and a group that reports a change in any of its members.
//
// Nothing here locks. LVGL is not thread-safe, so a subject is read and set on the thread that runs LVGL.
//
// This module comes from the CardputerZero app template, and its code is the template's. The app uses the
// whole number, the yes or no and the text; the other kinds are the rest of the template's kit.

#pragma once

#include "lvgl.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace reactive {

// What every kind shares: the LVGL subject, and its end. A Subject is not copied, because LVGL keeps the
// list of observers inside the lv_subject_t and every observer points back at it.
class Subject {
public:
    Subject() = default;
    virtual ~Subject();

    Subject(const Subject&) = delete;
    Subject& operator=(const Subject&) = delete;

    // The LVGL subject itself, for the LVGL functions that take one.
    lv_subject_t* native();
    const lv_subject_t* native() const;
    lv_subject_type_t type() const;

    // Calls every observer although the value is the same. Setting a value calls them by itself, and only
    // when the new value differs from the old one.
    void notify();

protected:
    // A kind initialises subject_ in its constructor with LVGL's function for that kind and then sets
    // initialized_, so that the destructor deinitialises only what was initialised.
    lv_subject_t subject_{};
    bool initialized_ = false;

    void deinit();
};

// A whole number. previous() is the value from before the latest set(). set_min() and set_max() give the
// bounds that later set() calls are held within; they do not move the value that is there already.
class IntSubject final : public Subject {
public:
    explicit IntSubject(int32_t value = 0);

    int32_t value() const;
    int32_t previous() const;
    void set(int32_t value);
    void set_min(int32_t value);
    void set_max(int32_t value);
};

// Yes or no. LVGL has no such kind, so this is a whole-number subject that holds 0 or 1, which is also what
// LVGL's own bindings expect: bind_checked, and bind_flag and bind_state with a value to compare with.
class BoolSubject final : public Subject {
public:
    explicit BoolSubject(bool value = false);

    bool value() const;
    bool previous() const;
    void set(bool value);
    void toggle();
};

// A decimal number, with bounds like the whole number. There only when LVGL is built with LV_USE_FLOAT.
#if LV_USE_FLOAT
class FloatSubject final : public Subject {
public:
    explicit FloatSubject(float value = 0.0F);

    float value() const;
    float previous() const;
    void set(float value);
    void set_min(float value);
    void set_max(float value);
};
#endif

// Text of at most Size - 1 bytes. The text lives in the object: LVGL copies what set() is given into buffer_
// and the text before it into previous_buffer_, so the caller's string may go away afterwards. Longer text
// is cut to fit, and a null pointer is stored as empty text.
template <std::size_t Size>
class StringSubject final : public Subject {
public:
    explicit StringSubject(const char* value = "") {
        lv_subject_init_string(&subject_, buffer_.data(), previous_buffer_.data(), Size, value);
        initialized_ = true;
    }

    const char* value() const {
        return lv_subject_get_string(native_mutable());
    }

    const char* previous() const {
        return lv_subject_get_previous_string(native_mutable());
    }

    void set(const char* value) {
        lv_subject_copy_string(native(), value ? value : "");
    }

private:
    // LVGL's getters take a subject that is not const, although they only read. This gives them one from a
    // const object.
    lv_subject_t* native_mutable() const {
        return const_cast<lv_subject_t*>(&subject_);
    }

    static_assert(Size > 0, "StringSubject requires storage for the null terminator");

    std::array<char, Size> buffer_{};
    std::array<char, Size> previous_buffer_{};
};

// A pointer to something the subject does not own, such as an image for bind_image_src. Observers are called
// when the pointer changes, not when what it points at does.
template <typename T = void>
class PointerSubject final : public Subject {
public:
    explicit PointerSubject(T* value = nullptr) {
        lv_subject_init_pointer(&subject_, value);
        initialized_ = true;
    }

    T* value() const {
        return static_cast<T*>(const_cast<void*>(lv_subject_get_pointer(native_mutable())));
    }

    T* previous() const {
        return static_cast<T*>(const_cast<void*>(lv_subject_get_previous_pointer(native_mutable())));
    }

    void set(T* value) {
        lv_subject_set_pointer(native(), value);
    }

private:
    lv_subject_t* native_mutable() const {
        return const_cast<lv_subject_t*>(&subject_);
    }
};

// A colour.
class ColorSubject final : public Subject {
public:
    explicit ColorSubject(lv_color_t value);

    lv_color_t value() const;
    lv_color_t previous() const;
    void set(lv_color_t value);
};

// A subject with no value of its own: its observers are called when any of the listed subjects changes. It
// is for a widget that shows several values together, and element() gives the observer the subject at an
// index, or null outside the list.
//
// The listed subjects have to exist before the group and to end after it. LVGL adds to each of them an
// observer that points at the group, and that observer is removed only when the listed subject itself ends.
// So once the group is gone, a listed subject must not change any more.
template <std::size_t Size>
class GroupSubject final : public Subject {
public:
    explicit GroupSubject(const std::array<Subject*, Size>& subjects) {
        for(std::size_t i = 0; i < Size; ++i) {
            subjects_[i] = subjects[i] ? subjects[i]->native() : nullptr;
        }
        lv_subject_init_group(&subject_, subjects_.data(), Size);
        initialized_ = true;
    }

    lv_subject_t* element(std::size_t index) {
        return lv_subject_get_group_element(native(), static_cast<int32_t>(index));
    }

private:
    static_assert(Size > 0, "GroupSubject requires at least one child subject");

    std::array<lv_subject_t*, Size> subjects_{};
};

} // namespace reactive
