"""Write the player guide in docs/guide from the launcher's help content.

The launcher and the guide share one source, help-content.json, so a corrected
instruction only has to be changed there. Run without arguments to rewrite the
pages, with --check to report pages that are out of date, or with article
identifiers to rewrite only those pages.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/client/resources/launcher/help-content.json"
GUIDE = ROOT / "docs/guide"
CATEGORIES = {
    "movement": "Movement and controls",
    "world": "Using the world",
    "equipment": "Hands and equipment",
    "weapons": "Weapons",
    "story": "Missions and scripted scenes",
}
SPOILER = "> This page describes a moment of the campaign.\n\n"


def title(article: dict) -> str:
    return article["text"]["en"]["title"]


def page(article: dict, articles: dict[str, dict], recipes: dict) -> str:
    text = article["text"]["en"]
    recipe = recipes[article["recipe"]]["en"]["steps"] if article.get("recipe") else []
    steps = [*recipe, *text.get("steps", [])]
    parts = [f"# {title(article)}\n\n"]
    if article["category"] == "story":
        parts.append(SPOILER)
    if text.get("intro"):
        parts.append(text["intro"] + "\n\n")
    if steps:
        parts.append("\n".join(f"{number}. {step}" for number, step in enumerate(steps, 1)) + "\n\n")
    related = [articles[name] for name in article.get("related") or []]
    if related:
        links = ", ".join(f"[{title(other)}]({other['id']}.md)" for other in related)
        parts.append(f"See also: {links}.\n\n")
    parts.append("[Back to the player guide](README.md)\n")
    return "".join(parts)


def index(articles: dict[str, dict], written: set[str]) -> str:
    lines = [
        "# Player guide",
        "",
        "How to play each part of the campaign in VR. The same instructions are in the",
        "launcher, in every language it supports. Buttons are those of Quest Touch",
        "controllers with the default bindings.",
        "",
        "These pages are written by `tools/build_player_guide.py`. To correct one, change",
        "`src/client/resources/launcher/help-content.json` and run the tool again.",
    ]
    for category, heading in CATEGORIES.items():
        entries = [a for a in articles.values() if a["category"] == category and a["id"] in written]
        if entries:
            lines += ["", f"## {heading}", ""]
            lines += [f"- [{title(article)}]({article['id']}.md)" for article in entries]
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("articles", nargs="*", help="article identifiers; all of them by default")
    parser.add_argument("--check", action="store_true", help="report outdated pages without writing")
    options = parser.parse_args()

    content = json.loads(SOURCE.read_text(encoding="utf-8"))
    articles = {article["id"]: article for article in content["articles"]}
    unknown = set(options.articles) - articles.keys()
    if unknown:
        parser.error(f"unknown article: {', '.join(sorted(unknown))}")
    selected = options.articles or list(articles)
    expected = {f"{name}.md": page(articles[name], articles, content["recipes"]) for name in selected}

    if options.check:
        expected["README.md"] = index(articles, set(selected))
        present = {path.name: path.read_text(encoding="utf-8") for path in GUIDE.glob("*.md")}
        outdated = sorted(name for name in expected.keys() | present.keys() if expected.get(name) != present.get(name))
        for name in outdated:
            print(f"out of date: docs/guide/{name}")
        return 1 if outdated else 0

    GUIDE.mkdir(parents=True, exist_ok=True)
    for name, text in expected.items():
        (GUIDE / name).write_text(text, encoding="utf-8", newline="\n")
    written = {path.stem for path in GUIDE.glob("*.md")} & articles.keys()
    (GUIDE / "README.md").write_text(index(articles, written), encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
