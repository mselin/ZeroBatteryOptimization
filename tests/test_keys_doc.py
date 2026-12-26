# SPDX-FileCopyrightText: 2026 mselin
# SPDX-License-Identifier: GPL-3.0-or-later
"""The keys in the README and on the help pages, held against the code.

Three places say which key does what: the table under "Keys" in README.md,
the help popup (src/view/widgets/help_popup.cpp), and the code that acts on a
key: the key map (src/app/key_map.h), the keys that work on every page
(handle_global in src/app/app.cpp, with the sets' keys from
src/model/power_model.cpp) and each page's on_key (src/view/screens). A key
that is added, moved or dropped in one of them and not in the others fails
here.

Nothing is built or run: the C++ sources are read as text, for their `case`
labels and the few other shapes named below. A source that no longer has one
of those shapes fails its reader, and the reader is then what to change.
"""

import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# The names LVGL has for the keys that are no character, as the code writes
# them, beside how the README and the help popup spell the same key.
NAMED_KEYS = {"SPACE": "kKeySpace", "ENTER": "LV_KEY_ENTER", "ESC": "LV_KEY_ESC"}

SCREENS = {
    "Tweaks": "tweaks_screen.cpp",
    "Sets": "sets_screen.cpp",
    "Measure": "measure_screen.cpp",
    "Keys": "dashboard_screen.cpp",
}


def source(*parts):
    with open(os.path.join(ROOT, *parts), encoding="utf-8") as handle:
        return handle.read()


def readme_keys_section():
    """The README from the heading "Keys" to the next heading."""
    return re.search(r"^## Keys\n(.*?)^## ", source("README.md"), re.M | re.S).group(1)


def readme_keys(text):
    """Every key the given README text names: what stands in backticks, in
    upper case, without the `fn` and `+` that are no keys of their own."""
    keys = {key.upper() for key in re.findall(r"`([^`]+)`", text)}
    return keys - {"FN", "+"}


def readme_table_keys():
    """The keys of the table's first column only."""
    rows = re.findall(r"^\| (.*?) \|", readme_keys_section(), re.M)
    return readme_keys("\n".join(rows[2:]))


def key_aliases():
    """What the key map turns a key into: {"F": "LV_KEY_UP", ...}. In the
    source that is a run of `case 'x':` lines above each `return LV_KEY_...;`."""
    aliases = {}
    waiting = []
    for line in source("src", "app", "key_map.h").splitlines():
        label = re.match(r"\s*case '(.)':", line)
        target = re.match(r"\s*return (LV_KEY_\w+);", line)
        if label:
            waiting.append(label.group(1).upper())
        elif target:
            aliases.update({key: target.group(1) for key in waiting})
            waiting = []
    return aliases


def case_labels(text):
    """The keys a piece of code has a `case` for: characters in upper case,
    and the names in NAMED_KEYS and LVGL's arrows as they are written."""
    characters = {key.upper() for key in re.findall(r"case '(.)':", text)}
    return characters | set(re.findall(r"case (LV_KEY_\w+|kKey\w+):", text))


def global_keys():
    """The keys that work on every page: the `case` labels of handle_global,
    the digits it gives to the pages, and the keys of the sets."""
    app = source("src", "app", "app.cpp")
    body = re.search(r"bool handle_global\(.*?\n    }\n", app, re.S).group(0)
    first, last = re.search(r"key >= '(\d)' && key <= '(\d)'\) \{\s*view_model_.show_page", body).groups()
    pages = {str(digit) for digit in range(int(first), int(last) + 1)}
    sets = set(re.findall(r'\{"[^"]+", \'(.)\', (?:true|false),', source("src", "model", "power_model.cpp")))
    return case_labels(body) | pages | sets


def screen_keys(file_name):
    """The keys one page acts on, from its on_key."""
    text = source("src", "view", "screens", file_name)
    return case_labels(re.search(r"::on_key\(.*?\n}\n", text, re.S).group(0))


def help_pages():
    """The key column of each help page: {"Tweaks": "F / X\\nSPACE...", ...}.
    The page for the Status screen has its keys in kGlobalKeys."""
    text = source("src", "view", "widgets", "help_popup.cpp")
    literal = r'"((?:[^"\\]|\\.)*)"'
    pages = dict(re.findall(r"return \{\s*" + literal + r",\s*" + literal + ",", text))
    pages["Keys"] = re.search(r"kGlobalKeys = " + literal, text).group(1)
    return pages


def help_keys(column):
    """The keys a help page's key column names, in upper case."""
    words = re.split(r"[\s/,]+|\\n", column)
    return {word.upper() for word in words if word and word != "hold"}


class KeysDocumentationTest(unittest.TestCase):
    def test_the_readers_find_the_code(self):
        self.assertEqual(key_aliases()["F"], "LV_KEY_UP")
        self.assertEqual(key_aliases()["/"], "LV_KEY_RIGHT")
        self.assertLessEqual({"4", "5", "6", "7", "8", "1", "2", "3", "9", "0", "R", "B", "T"}, global_keys())
        self.assertEqual(set(help_pages()), set(SCREENS))
        self.assertIn("SPACE", help_keys(help_pages()["Tweaks"]))
        self.assertIn("ESC", readme_table_keys())
        for file_name in SCREENS.values():
            self.assertIn("LV_KEY_ENTER", screen_keys(file_name))

    def test_every_key_in_the_readme_does_something(self):
        handled = global_keys() | set(key_aliases())
        for file_name in SCREENS.values():
            handled |= screen_keys(file_name)
        handled.add("LV_KEY_ESC")  # taken before the pages see it: handle_key in app.cpp
        self.assertIn("key == LV_KEY_ESC", source("src", "app", "app.cpp"))
        for key in sorted(readme_table_keys()):
            with self.subTest(key=key):
                self.assertIn(NAMED_KEYS.get(key, key), handled)

    def test_every_key_the_code_takes_is_in_the_readme(self):
        documented = readme_keys(readme_keys_section())
        named = {code: name for name, code in NAMED_KEYS.items()}
        taken = global_keys() | set(key_aliases())
        for file_name in SCREENS.values():
            taken |= screen_keys(file_name)
        taken -= set(key_aliases().values())  # LVGL's arrows and Enter: the README names their keys
        taken.add("LV_KEY_ENTER")
        for key in sorted(taken):
            with self.subTest(key=key):
                self.assertIn(named.get(key, key), documented)

    def test_every_key_on_a_help_page_is_in_the_readme(self):
        documented = readme_keys(readme_keys_section())
        for title, column in sorted(help_pages().items()):
            for key in sorted(help_keys(column)):
                with self.subTest(page=title, key=key):
                    self.assertIn(key, documented)

    def test_a_help_page_lists_only_keys_that_work_on_its_page(self):
        aliases = key_aliases()
        everywhere = global_keys() | {"LV_KEY_ESC"}
        for title, column in sorted(help_pages().items()):
            works = everywhere | screen_keys(SCREENS[title])
            if title == "Keys":
                # The Status page's help is the general one: it names the
                # arrows, which are for the other pages.
                works |= set(aliases.values())
            for key in sorted(help_keys(column)):
                code = NAMED_KEYS.get(key, aliases.get(key, key))
                with self.subTest(page=title, key=key):
                    self.assertIn(code, works)

    def test_no_key_means_two_things(self):
        # A letter the key map turns into an arrow never reaches a page or
        # handle_global as that letter, so a `case` for it would be dead.
        arrows = set(key_aliases())
        self.assertEqual(arrows & global_keys(), set())
        for file_name in SCREENS.values():
            with self.subTest(screen=file_name):
                self.assertEqual(arrows & screen_keys(file_name), set())


if __name__ == "__main__":
    unittest.main()
