import sqlite3
import tempfile
import unittest
from pathlib import Path

from create_showcase_db import build_showcase


class ShowcaseTest(unittest.TestCase):
    def test_preserves_existing_workspace(self):
        repo = Path(__file__).resolve().parent.parent
        with tempfile.TemporaryDirectory() as folder:
            dest = Path(folder) / "showcase"
            build_showcase(dest, repo)
            db = sqlite3.connect(dest / "data.db")
            try:
                self.assertEqual(db.execute("PRAGMA integrity_check").fetchone(), ("ok",))
                self.assertEqual(db.execute("SELECT count(*) FROM collections").fetchone(), (4,))
            finally:
                db.close()
            (dest / "files" / "personal.txt").write_text("Keep this file")
            before = {p: p.read_bytes() for p in dest.rglob("*") if p.is_file()}
            with self.assertRaises(FileExistsError):
                build_showcase(dest, repo)
            self.assertEqual(before, {p: p.read_bytes() for p in dest.rglob("*") if p.is_file()})


if __name__ == "__main__":
    unittest.main()
