"""Check that documentation links resolve and that the index names every guide."""
from pathlib import Path
import re
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
LINK = re.compile(r"\]\(([^)\s]+)\)")


def documents() -> list[Path]:
    listed = subprocess.check_output(["git", "ls-files", "*.md"], cwd=ROOT, text=True, encoding="utf-8")
    return [ROOT / name for name in listed.splitlines() if not name.startswith("deps/")]


def anchors(path: Path) -> set[str]:
    headings = re.findall(r"^#+ (.*)$", path.read_text(encoding="utf-8"), re.MULTILINE)
    return {re.sub(r"[^\w\- ]", "", heading.lower()).strip().replace(" ", "-") for heading in headings}


class DocumentationLinks(unittest.TestCase):
    def test_relative_links_resolve(self) -> None:
        for source in documents():
            for target in LINK.findall(source.read_text(encoding="utf-8")):
                if target.startswith(("http://", "https://", "mailto:")):
                    continue
                name, _, anchor = target.partition("#")
                path = source.parent / name if name else source
                with self.subTest(document=source.name, link=target):
                    self.assertTrue(path.exists())
                    if anchor and path.suffix == ".md":
                        self.assertIn(anchor, anchors(path))

    def test_index_names_every_guide(self) -> None:
        index = (ROOT / "docs/README.md").read_text(encoding="utf-8")
        # dlss.md only forwards older links to the upscaling guide.
        for guide in sorted((ROOT / "docs").glob("*.md")):
            if guide.name not in {"README.md", "dlss.md"}:
                with self.subTest(guide=guide.name):
                    self.assertIn(f"({guide.name})", index)

    def test_player_guide_matches_the_launcher_help(self) -> None:
        self.assert_up_to_date("build_player_guide.py")

    def test_settings_reference_matches_the_launcher(self) -> None:
        self.assert_up_to_date("build_settings_guide.py")

    def assert_up_to_date(self, tool: str) -> None:
        command = [sys.executable, str(ROOT / "tools" / tool), "--check"]
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
