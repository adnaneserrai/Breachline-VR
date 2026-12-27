"""Write the player guide in docs/guide from the launcher's help content.

The launcher and the guide share one source, help-content.json, so a corrected
instruction only has to be changed there. Run without arguments to rewrite the
pages, with --check to report pages that are out of date, or with article
identifiers to rewrite only those pages.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/client/resources/launcher/help-content.json"
GUIDE = ROOT / "docs/guide"
CATEGORIES = ("movement", "world", "equipment", "weapons", "story")


@dataclass(frozen=True)
class Language:
    """The words around the instructions; the instructions come from the launcher."""

    folder: str
    heading: str
    intro: str
    categories: tuple[str, ...]
    spoiler: str
    related: str
    back: str


LANGUAGES = {
    "en": Language(
        folder="",
        heading="Player guide",
        intro="""How to play each part of the campaign in VR. The same instructions are in the
launcher, in every language it supports. Buttons are those of Quest Touch
controllers with the default bindings.""",
        categories=(
            "Movement and controls",
            "Using the world",
            "Hands and equipment",
            "Weapons",
            "Missions and scripted scenes",
        ),
        spoiler="This page describes a moment of the campaign.",
        related="See also:",
        back="Back to the player guide",
    ),
    "fr": Language(
        folder="fr",
        heading="Guide du joueur",
        intro="""Comment jouer chaque partie de la campagne en VR. Les mêmes explications sont
dans le launcher. Les boutons sont ceux des manettes Quest Touch, avec les
réglages d'origine.""",
        categories=(
            "Déplacements et contrôles",
            "Interactions avec le monde",
            "Mains et équipement",
            "Armes",
            "Missions et scènes scénarisées",
        ),
        spoiler="Cette page raconte un moment de la campagne.",
        related="Voir aussi :",
        back="Retour au guide du joueur",
    ),
    "es": Language(
        folder="es",
        heading="Guía del jugador",
        intro="""Cómo jugar cada parte de la campaña en VR. Las mismas instrucciones están en el
launcher. Los botones son los de los mandos Quest Touch con la configuración
predeterminada.""",
        categories=(
            "Movimiento y controles",
            "Interacción con el entorno",
            "Manos y equipo",
            "Armas",
            "Misiones y escenas de la historia",
        ),
        spoiler="Esta página describe un momento de la campaña.",
        related="Ver también:",
        back="Volver a la guía del jugador",
    ),
    "de": Language(
        folder="de",
        heading="Spielerhandbuch",
        intro="""So spielst du jeden Teil der Kampagne in VR. Dieselben Anleitungen stehen im
Launcher. Die Tasten gelten für Quest-Touch-Controller mit der
Standardbelegung.""",
        categories=(
            "Bewegung und Steuerung",
            "Interaktion mit der Umgebung",
            "Hände und Ausrüstung",
            "Waffen",
            "Missionen und Skriptszenen",
        ),
        spoiler="Diese Seite beschreibt einen Moment der Kampagne.",
        related="Siehe auch:",
        back="Zurück zum Spielerhandbuch",
    ),
}
MAINTENANCE = """These pages are written by `tools/build_player_guide.py`. To correct one, change
`src/client/resources/launcher/help-content.json` and run the tool again."""


def translated(texts: dict, language: str):
    return texts.get(language) or texts["en"]


def title(article: dict, language: str = "en") -> str:
    return translated(article["text"], language)["title"]


def page(article: dict, articles: dict[str, dict], recipes: dict, language: str = "en") -> str:
    words = LANGUAGES[language]
    text = translated(article["text"], language)
    recipe = translated(recipes[article["recipe"]], language)["steps"] if article.get("recipe") else []
    steps = [*recipe, *text.get("steps", [])]
    parts = [f"# {title(article, language)}\n\n"]
    if article["category"] == "story":
        parts.append(f"> {words.spoiler}\n\n")
    if text.get("intro"):
        parts.append(text["intro"] + "\n\n")
    if steps:
        parts.append("\n".join(f"{number}. {step}" for number, step in enumerate(steps, 1)) + "\n\n")
    related = [articles[name] for name in article.get("related") or []]
    if related:
        links = ", ".join(f"[{title(other, language)}]({other['id']}.md)" for other in related)
        parts.append(f"{words.related} {links}.\n\n")
    parts.append(f"[{words.back}](README.md)\n")
    return "".join(parts)


def index(articles: dict[str, dict], written: set[str], language: str = "en") -> str:
    words = LANGUAGES[language]
    lines = [f"# {words.heading}", "", words.intro, "", MAINTENANCE]
    for category, heading in zip(CATEGORIES, words.categories, strict=True):
        entries = [a for a in articles.values() if a["category"] == category and a["id"] in written]
        if entries:
            lines += ["", f"## {heading}", ""]
            lines += [f"- [{title(article, language)}]({article['id']}.md)" for article in entries]
    return "\n".join(lines) + "\n"


def outdated(content: dict, articles: dict[str, dict], language: str) -> list[str]:
    folder = GUIDE / LANGUAGES[language].folder
    expected = {f"{name}.md": page(article, articles, content["recipes"], language) for name, article in articles.items()}
    expected["README.md"] = index(articles, set(articles), language)
    present = {path.name: path.read_text(encoding="utf-8") for path in folder.glob("*.md")}
    names = expected.keys() | present.keys()
    return [f"{folder.relative_to(ROOT).as_posix()}/{name}" for name in sorted(names) if expected.get(name) != present.get(name)]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("articles", nargs="*", help="article identifiers; all of them by default")
    parser.add_argument("--language", choices=LANGUAGES, action="append", help="all languages by default")
    parser.add_argument("--check", action="store_true", help="report outdated pages without writing")
    options = parser.parse_args()

    content = json.loads(SOURCE.read_text(encoding="utf-8"))
    articles = {article["id"]: article for article in content["articles"]}
    unknown = set(options.articles) - articles.keys()
    if unknown:
        parser.error(f"unknown article: {', '.join(sorted(unknown))}")
    languages = options.language or list(LANGUAGES)

    if options.check:
        names = [name for language in languages for name in outdated(content, articles, language)]
        for name in names:
            print(f"out of date: {name}")
        return 1 if names else 0

    for language in languages:
        folder = GUIDE / LANGUAGES[language].folder
        folder.mkdir(parents=True, exist_ok=True)
        for name in options.articles or articles:
            text = page(articles[name], articles, content["recipes"], language)
            (folder / f"{name}.md").write_text(text, encoding="utf-8", newline="\n")
        written = {path.stem for path in folder.glob("*.md")} & articles.keys()
        (folder / "README.md").write_text(index(articles, written, language), encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
