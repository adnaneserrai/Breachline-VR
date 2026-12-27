"""Check how the player guide and the settings reference are written."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import build_player_guide
import build_settings_guide

RECIPES = {"magazine": {"en": {"steps": ["Remove the magazine."]}}}


def article(name: str, category: str = "weapons", **extra) -> dict:
    return {"id": name, "category": category, "text": {"en": {"title": name.upper(), "steps": ["Fire."]}}, **extra}


class PlayerGuide(unittest.TestCase):
    def test_shared_steps_come_before_the_weapon_steps(self) -> None:
        page = build_player_guide.page(article("m4", recipe="magazine"), {}, RECIPES)
        self.assertIn("1. Remove the magazine.\n2. Fire.\n", page)

    def test_related_pages_are_linked_by_title(self) -> None:
        articles = {"reload": article("reload")}
        page = build_player_guide.page(article("m4", related=["reload"]), articles, RECIPES)
        self.assertIn("See also: [RELOAD](reload.md).", page)

    def test_only_mission_pages_announce_the_campaign(self) -> None:
        spoiler = build_player_guide.LANGUAGES["en"].spoiler
        self.assertIn(spoiler, build_player_guide.page(article("climb", "story"), {}, RECIPES))
        self.assertNotIn(spoiler, build_player_guide.page(article("m4"), {}, RECIPES))

    def test_index_lists_only_written_pages(self) -> None:
        text = build_player_guide.index({name: article(name) for name in ("m4", "scar")}, {"m4"})
        self.assertIn("(m4.md)", text)
        self.assertNotIn("(scar.md)", text)
        self.assertNotIn("Using the world", text)

    def test_translated_pages_use_their_own_words(self) -> None:
        story = article("climb", "story")
        story["text"]["fr"] = {"title": "Escalade", "steps": ["Grimpez."]}
        page = build_player_guide.page(story, {}, RECIPES, "fr")
        self.assertTrue(page.startswith("# Escalade\n"))
        self.assertIn(build_player_guide.LANGUAGES["fr"].spoiler, page)
        self.assertIn("1. Grimpez.", page)

    def test_missing_translation_falls_back_to_english(self) -> None:
        page = build_player_guide.page(article("m4", recipe="magazine"), {}, RECIPES, "fr")
        self.assertIn("1. Remove the magazine.\n2. Fire.\n", page)

    def test_every_language_names_every_category(self) -> None:
        for language, words in build_player_guide.LANGUAGES.items():
            with self.subTest(language=language):
                self.assertEqual(len(words.categories), len(build_player_guide.CATEGORIES))
                self.assertTrue(all(words.categories))


class SettingsReference(unittest.TestCase):
    def test_groups_keep_the_launcher_order(self) -> None:
        fields = [{"category": "basics", "group": name} for name in ("turning", "comfort", "turning")]
        self.assertEqual(build_settings_guide.groups(fields), [("basics", "turning"), ("basics", "comfort")])

    def test_texts_stay_inside_one_table_cell(self) -> None:
        self.assertEqual(build_settings_guide.cell("one\ntwo | three"), "one two \\| three")


if __name__ == "__main__":
    unittest.main()
