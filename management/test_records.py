"""Focused checks for authoritative paths and archived evidence."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


READER = Path(__file__).with_name("records.py")


class RecordReaderTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.write("tasks/nv-003.md", "# NV-003\n\n- Status: IN_REVIEW\n")
        self.write("archive/tasks/nv-001.md", "# NV-001\n\n- Status: COMPLETED\n")
        self.write("archive/changelog/2026/12/07.md", "# 2026-12-07\n\n[NV-001](../../../tasks/nv-001.md)\n")
        files = {}
        for path in self.root.rglob("*.md"):
            relative = path.relative_to(self.root).as_posix()
            files[relative] = {"destination": relative, "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
        self.write("migration-manifest.json", json.dumps({"files": files}))

    def write(self, name, body):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(body, encoding="utf-8", newline="\n")

    def invoke(self, *args):
        return subprocess.run(
            [sys.executable, "-I", "-B", str(READER), "--root", str(self.root), *args],
            capture_output=True, text=True, encoding="utf-8", timeout=10,
        )

    def test_lookup_and_calendar(self):
        for identifier, expected in (("nv-003", "IN_REVIEW"), ("NV-001", "COMPLETED")):
            run = self.invoke("get", identifier)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertIn(expected, run.stdout)
        run = self.invoke("history", "2026-12-07")
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertIn("NV-001", run.stdout)

    def test_reject_duplicate_identity(self):
        self.write("tasks/nv-001.md", "# NV-001\n\n- Status: APPROVED\n")
        run = self.invoke("get", "NV-001")
        self.assertEqual(run.returncode, 2, run.stderr)
        self.assertIn("Duplicate record NV-001", run.stderr)

    def test_archived_bytes_and_editable_record(self):
        self.assertEqual(self.invoke("validate", "--verify-import").returncode, 0)
        self.write("tasks/nv-003.md", "# NV-003\n\n- Status: APPROVED\n")
        self.assertEqual(self.invoke("validate").returncode, 0)
        self.assertIn("Digest differs", self.invoke("validate", "--verify-import").stderr)
        self.write("archive/tasks/nv-001.md", "# NV-001\n\n- Status: COMPLETED\n\nAltered.")
        self.assertIn("Digest differs", self.invoke("validate").stderr)

    def test_reject_missing_links_and_misplaced_status(self):
        self.write("tasks/nv-003.md", "# NV-003\n\n- Status: APPROVED\n\n[missing](nv-999.md)\n")
        self.assertIn("Link target missing", self.invoke("validate").stderr)
        self.write("tasks/nv-003.md", "# NV-003\n\n- Status: COMPLETED\n")
        self.assertIn("Unexpected lifecycle location", self.invoke("validate").stderr)
