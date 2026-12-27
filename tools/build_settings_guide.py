"""Write docs/settings.md from the launcher's settings and English texts.

Run without arguments to rewrite the page, with --check to report whether it is
out of date, or with --groups N to write only the first N groups.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LAUNCHER = ROOT / "src/client/resources/launcher"
GUIDE = ROOT / "docs/settings.md"
TYPES = {"toggle": "On or off", "choice": "Choice", "number": "Number"}
INTRO = """# Launcher settings

Every setting of the launcher's VR page, in the order the launcher shows them.
The name in the last column is the console variable, for use in `config.cfg`.

This page is written by `tools/build_settings_guide.py` from the launcher's own
texts. Run the tool again after changing a setting.
"""


def cell(text: str) -> str:
    return " ".join(text.split()).replace("|", "\\|")


def groups(fields: list[dict]) -> list[tuple[str, str]]:
    return list(dict.fromkeys((field["category"], field["group"]) for field in fields))


def render(fields: list[dict], texts: dict[str, str], count: int | None) -> str:
    parts = [INTRO]
    category = None
    for name, group in groups(fields)[:count]:
        if name != category:
            category = name
            parts.append(f"\n## {texts['settings.' + name]}\n")
        parts.append(f"\n### {texts[group]}\n\n| Setting | Type | What it does | Variable |\n| --- | --- | --- | --- |\n")
        for field in fields:
            if (field["category"], field["group"]) != (name, group):
                continue
            description = texts[field["description"]] if field.get("description") else ""
            parts.append(
                f"| {cell(texts[field['label']])} | {TYPES[field['type']]} "
                f"| {cell(description)} | `{field['name']}` |\n"
            )
    return "".join(parts)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="report an outdated page without writing")
    parser.add_argument("--groups", type=int, help="write only the first groups")
    options = parser.parse_args()
    fields = json.loads((LAUNCHER / "settings-schema.json").read_text(encoding="utf-8"))
    texts = json.loads((LAUNCHER / "locales/en.json").read_text(encoding="utf-8"))
    text = render(fields, texts, options.groups)
    if options.check:
        if GUIDE.read_text(encoding="utf-8") != text:
            print("out of date: docs/settings.md")
            return 1
        return 0
    GUIDE.write_text(text, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
