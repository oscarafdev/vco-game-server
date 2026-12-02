import hashlib
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch as mock_patch

from scripts.client_compat import apply, restore


class ClientCompatTests(unittest.TestCase):
    original = b"Original DLL"
    patched = b"original DLL"
    other = b"Another patch"
    manifest = {
        "name": "test-patch",
        "file": "Test.dll",
        "original": hashlib.sha256(original).hexdigest().upper(),
        "patched": hashlib.sha256(patched).hexdigest().upper(),
        "edits": [(0, "4f", "6f")],
    }

    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.client = Path(directory.name)
        self.dll = self.client / self.manifest["file"]
        self.backup = self.dll.with_suffix(".dll.orig")
        self.dll.write_bytes(self.original)

    def test_round_trip_and_idempotence(self):
        apply(self.client, self.manifest)
        apply(self.client, self.manifest)
        self.assertEqual(self.dll.read_bytes(), self.patched)
        self.assertEqual(self.backup.read_bytes(), self.original)
        restore(self.client, self.manifest)
        restore(self.client, self.manifest)
        self.assertEqual(self.dll.read_bytes(), self.original)

    def test_restore_rejects_another_build_with_a_valid_backup(self):
        self.dll.write_bytes(self.other)
        self.backup.write_bytes(self.original)
        with self.assertRaisesRegex(SystemExit, "refusing to restore"):
            restore(self.client, self.manifest)
        self.assertEqual(self.dll.read_bytes(), self.other)
        self.assertEqual(self.backup.read_bytes(), self.original)

    def test_apply_rejects_an_existing_invalid_backup(self):
        self.backup.write_bytes(self.other)
        with self.assertRaisesRegex(SystemExit, "no verified original"):
            apply(self.client, self.manifest)
        self.assertEqual(self.dll.read_bytes(), self.original)
        self.assertEqual(self.backup.read_bytes(), self.other)

    def test_restore_rejects_an_invalid_backup(self):
        self.dll.write_bytes(self.patched)
        self.backup.write_bytes(self.other)
        with self.assertRaisesRegex(SystemExit, "no verified original"):
            restore(self.client, self.manifest)
        self.assertEqual(self.dll.read_bytes(), self.patched)

    def test_failed_replacement_preserves_the_dll_and_backup(self):
        with mock_patch.object(Path, "replace", side_effect=PermissionError):
            with self.assertRaises(PermissionError):
                apply(self.client, self.manifest)
        self.assertEqual(self.dll.read_bytes(), self.original)
        self.assertEqual(self.backup.read_bytes(), self.original)
        self.assertEqual(set(self.client.iterdir()), {self.dll, self.backup})
