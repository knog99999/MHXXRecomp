"""Check host UI translation coverage without game files or external packages."""
import ast
from collections import Counter
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
LITERAL = r'"(?:\\.|[^"\\])*"'
STRING = LITERAL + r'(?:\s*' + LITERAL + r')*'


def literals(text):
    # C and C++ concatenate adjacent string literals, including across lines.
    return [ast.literal_eval('(' + value + ')') for value in re.findall(STRING, text)]


def visible_labels():
    source = (ROOT / "runtime/settings_panel.cpp").read_text(encoding="utf-8")
    source = re.sub(r'//[^\n]*|/\*.*?\*/', '', source, flags=re.S)
    # INI keys and the prefix used to parse help lines are not displayed.
    source = re.sub(r'\b(?:ini|cold|lo|hi)\(' + LITERAL + r'\)', '', source)
    source = re.sub(r'\bpad_ini_keys\[.*?\]\s*=\s*\{[^}]*\}', '', source)
    unchanged = {"English", "Español", "한국어", "Xbox", "Switch", "PlayStation", "Paperlogy",
                 "FSR", "MSAA", "FXAA", "Discord", "Settings##main", "Settings##dropdown", "Default: ",
                 "A", "B", "X", "Y", "L", "R", "ZL", "ZR", "LB", "RB", "LT", "RT", "LS", "RS",
                 "L1", "R1", "L2", "R2", "L3", "R3"}
    return {text for text in literals(source) if text and
            (text[0].isupper() or " " in text) and any(c.isalpha() for c in text)} - unchanged


class SettingsLocaleTest(unittest.TestCase):
    def test_catalog_and_visible_labels(self):
        catalog = (ROOT / "runtime/settings_locale.h").read_text(encoding="utf-8")
        self.assertNotIn(chr(0xfffd), catalog)
        tables = re.findall(r'\*en, \*(\w+);\s*\} messages\[\] = \{(.*?)\n\s*\};', catalog, re.S)
        samples = {"es": ("Varios", "Cazador", "Restablecer esta pestaña"),
                   "ko": ("기타", "헌터", "이 탭 초기화")}
        self.assertCountEqual([lang for lang, _ in tables], samples.keys())

        labels = visible_labels()
        self.assertIn("Graphics & Audio", labels)
        network = (ROOT / "runtime/net/ldn.c").read_text(encoding="utf-8")
        notices = {literals(value)[0] for value in re.findall(r'UI_TEXT\((' + STRING + r')\)', network)}
        self.assertTrue(notices)
        errors = (ROOT / "runtime/config_store.c").read_text(encoding="utf-8")
        messages = [literals(value)[-1] for value in re.findall(r'fail\([^;]*?' + LITERAL + r'\)', errors)]
        table = (ROOT / "runtime/config.c").read_text(encoding="utf-8")
        messages += [literals(value)[0] for value in re.findall(r'#define ERR_\w+ +(' + LITERAL + ')', table)]
        self.assertTrue(messages)

        for lang, body in tables:
            with self.subTest(language=lang):
                pairs = [tuple(literals(value)) for value in re.findall(
                    r'\{\s*' + STRING + r'\s*,\s*' + STRING + r'\s*\}', body)]
                counts = Counter(en for en, _ in pairs)
                self.assertFalse([key for key, count in counts.items() if count > 1])
                self.assertTrue(all(en.strip() and translated.strip() for en, translated in pairs))
                translations = dict(pairs)
                self.assertEqual(tuple(translations[key] for key in ("Misc", "Hunter", "Reset this tab")), samples[lang])
                missing = (labels | notices | set(messages)) - translations.keys()
                self.assertFalse(missing, f"Untranslated {lang} messages: {sorted(missing)}")


if __name__ == "__main__":
    unittest.main()
