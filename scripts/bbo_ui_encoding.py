#!/usr/bin/env python3
"""Configure the supplied ENG client's original UI code page for Western text.

Close BBO before applying or restoring. This changes one INI value, not binaries,
language selection, resources, server connections or gameplay preferences.
"""
import argparse
import json
from pathlib import Path
import re

from bbo_client import digest, write_atomic


UI_MODULE_HASH = 'ee176e940a867d060f396e59be4eb8cb4254304b88e052359f798daa9dae5641'


def setting(data, section, key, replacement=None):
    """Read/replace one decimal INI value while preserving every other byte."""
    headers = list(re.finditer(rb'(?mi)^[ \t]*\[([^\]\r\n]+)\][ \t]*\r?$', data))
    sections = [(index, header) for index, header in enumerate(headers)
                if header[1].strip().lower() == section.encode('ascii').lower()]
    if len(sections) != 1:
        raise ValueError(f'Expected exactly one [{section}] section')
    index, header = sections[0]
    start = header.end()
    end = headers[index + 1].start() if index + 1 < len(headers) else len(data)
    pattern = rb'(?mi)^[ \t]*' + re.escape(key.encode('ascii')) + rb'[ \t]*=[ \t]*([^\r\n]*)'
    entries = list(re.finditer(pattern, data[start:end]))
    if len(entries) != 1:
        raise ValueError(f'Expected exactly one {key} in [{section}]')
    value = re.fullmatch(rb'([0-9]+)([ \t]*(?:[;#].*)?)', entries[0][1])
    if not value:
        raise ValueError(f'Expected a decimal {key} value')
    current = int(value[1])
    if replacement is None:
        return current
    offset = start + entries[0].start(1)
    return data[:offset] + str(replacement).encode('ascii') + data[offset + len(value[1]):]


def configure(root, state_dir):
    if digest((root / 'voyage/dll/UILogic_Main.dll').read_bytes()) != UI_MODULE_HASH:
        raise ValueError('Unsupported BBO UI module; this setting is verified only for the supplied ENG client')
    if setting((root / 'voyage/Login_set.INI').read_bytes(), 'Language', 'Save') != 0:
        raise ValueError('Expected the original ENG language selection (Save=0); other languages override this code page')
    path = root / 'voyage/core.ini'
    original = path.read_bytes()
    manifest_path = state_dir / 'ui-codepage.json'
    if manifest_path.exists():
        previous = json.loads(manifest_path.read_text(encoding='utf-8'))
        if previous['client'] != str(root):
            raise ValueError('Backup belongs to a different client installation')
        if previous['active']:
            if digest(original) != previous['configuredHash']:
                raise ValueError('core.ini changed after configuration; preserve that change first')
            print('BBO Western UI code page already configured')
            return
    current = setting(original, 'ui', 'codepage')
    if current not in (936, 1252):
        raise ValueError('Expected the supplied ENG codepage=936 or Western codepage=1252')
    configured = setting(original, 'ui', 'codepage', 1252)
    state_dir.mkdir(parents=True, exist_ok=True)
    write_atomic(state_dir / 'voyage-core.ini.original', original)
    manifest = {'client': str(root), 'active': True, 'originalHash': digest(original),
                'configuredHash': digest(configured), 'originalCodepage': current, 'codepage': 1252}
    write_atomic(manifest_path, json.dumps(manifest, indent=2).encode('utf-8'))
    write_atomic(path, configured)
    print('BBO UI codepage=1252 configured; restart the client to load it')


def restore(root, state_dir):
    manifest_path = state_dir / 'ui-codepage.json'
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    if manifest['client'] != str(root):
        raise ValueError('Backup belongs to a different client installation')
    if not manifest['active']:
        print('Original BBO UI configuration already restored')
        return
    original = (state_dir / 'voyage-core.ini.original').read_bytes()
    if digest(original) != manifest['originalHash']:
        raise ValueError('Original UI configuration backup hash mismatch')
    path = root / 'voyage/core.ini'
    if digest(path.read_bytes()) not in (manifest['configuredHash'], manifest['originalHash']):
        raise ValueError('core.ini changed after configuration; preserve that change first')
    write_atomic(path, original)
    manifest['active'] = False
    write_atomic(manifest_path, json.dumps(manifest, indent=2).encode('utf-8'))
    print('Original BBO UI configuration restored and verified')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['configure', 'restore'])
    parser.add_argument('client', type=Path, help='BBO installation containing voyage/Core.exe')
    args = parser.parse_args()
    try:
        root = args.client.resolve(strict=True)
        if not (root / 'voyage/Core.exe').is_file():
            raise ValueError('Expected a BBO installation containing voyage/Core.exe')
        key = digest(str(root).casefold().encode('utf-8'))[:16]
        state_dir = Path(__file__).resolve().parents[1] / '.itconfig/bbo-clients' / key
        (configure if args.action == 'configure' else restore)(root, state_dir)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
