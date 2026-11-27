"""Backup, byte preservation and tamper guards for the original ENG UI setting."""
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
import bbo_ui_encoding as ui


class UiEncodingTests(unittest.TestCase):
    ORIGINAL = b';keep\xff\r\n[other]\r\ncodepage=7\r\n[UI]\r\n codepage = 936 ;keep comment\r\n[next]\r\nx=1\r\n'

    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name) / 'client'
        self.state = Path(temporary.name) / 'state'
        (self.root / 'voyage/dll').mkdir(parents=True)
        (self.root / 'voyage/dll/UILogic_Main.dll').write_bytes(b'fixture')
        (self.root / 'voyage/Login_set.INI').write_bytes(b'[Language]\nSave=0\n')
        self.target = self.root / 'voyage/core.ini'
        self.target.write_bytes(self.ORIGINAL)
        self.addCleanup(patch.stopall)
        patch.object(ui, 'UI_MODULE_HASH', ui.digest(b'fixture')).start()
        patch('sys.stdout', io.StringIO()).start()

    def test_roundtrip_and_idempotence_preserve_every_other_byte(self):
        ui.configure(self.root, self.state)
        expected = self.ORIGINAL.replace(b'936', b'1252')
        self.assertEqual(self.target.read_bytes(), expected)
        ui.configure(self.root, self.state)
        self.assertEqual((self.state / 'voyage-core.ini.original').read_bytes(), self.ORIGINAL)
        ui.restore(self.root, self.state)
        ui.restore(self.root, self.state)
        self.assertEqual(self.target.read_bytes(), self.ORIGINAL)
        self.assertFalse(json.loads((self.state / 'ui-codepage.json').read_text())['active'])

    def test_modified_target_is_preserved_on_configure_and_restore(self):
        ui.configure(self.root, self.state)
        changed = self.target.read_bytes() + b';user edit\n'
        self.target.write_bytes(changed)
        for action in (ui.configure, ui.restore):
            with self.assertRaisesRegex(ValueError, 'changed after configuration'):
                action(self.root, self.state)
            self.assertEqual(self.target.read_bytes(), changed)

    def test_corrupt_backup_is_not_restored(self):
        ui.configure(self.root, self.state)
        configured = self.target.read_bytes()
        (self.state / 'voyage-core.ini.original').write_bytes(b'bad backup')
        with self.assertRaisesRegex(ValueError, 'backup hash mismatch'):
            ui.restore(self.root, self.state)
        self.assertEqual(self.target.read_bytes(), configured)

    def test_wrong_client_manifest_is_rejected(self):
        ui.configure(self.root, self.state)
        path = self.state / 'ui-codepage.json'
        manifest = json.loads(path.read_text())
        manifest['client'] = 'another client'
        path.write_text(json.dumps(manifest))
        for action in (ui.configure, ui.restore):
            with self.assertRaisesRegex(ValueError, 'different client'):
                action(self.root, self.state)

    def test_other_language_or_module_is_rejected_without_writing(self):
        (self.root / 'voyage/Login_set.INI').write_bytes(b'[Language]\nSave=1\n')
        with self.assertRaisesRegex(ValueError, 'ENG language'):
            ui.configure(self.root, self.state)
        (self.root / 'voyage/dll/UILogic_Main.dll').write_bytes(b'another release')
        with self.assertRaisesRegex(ValueError, 'Unsupported BBO'):
            ui.configure(self.root, self.state)
        self.assertEqual(self.target.read_bytes(), self.ORIGINAL)
        self.assertFalse(self.state.exists())

    def test_ambiguous_missing_and_non_numeric_settings_are_rejected(self):
        for data in (b'[ui]\nx=1\n', b'[ui]\ncodepage=no\n',
                     b'[ui]\ncodepage=936\ncodepage=1252\n',
                     b'[ui]\ncodepage=936\n[UI]\ncodepage=936\n'):
            with self.subTest(data=data), self.assertRaises(ValueError):
                ui.setting(data, 'ui', 'codepage', 1252)


if __name__ == '__main__':
    unittest.main()
