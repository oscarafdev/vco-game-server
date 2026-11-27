#!/usr/bin/env python3
"""Configure/restore the supplied BBO client without modifying its binaries."""
import argparse
import hashlib
import ipaddress
import json
import os
from pathlib import Path
import bbo_login_ini


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write_atomic(path, data):
    temporary = path.with_name(path.name + '.vco-new')
    temporary.write_bytes(data)
    os.replace(temporary, path)


def connect(root, state_dir, address, port):
    manifest_path = state_dir / 'connection.json'
    if manifest_path.exists():
        previous = json.loads(manifest_path.read_text(encoding='utf-8'))
        if previous['active']:
            raise ValueError('Client already configured; restore it before changing the connection')
    state_dir.mkdir(parents=True, exist_ok=True)
    entries = []
    for relative in ['login.ini', 'voyage/login.ini']:
        path = root / relative
        entry = {'relative': relative, 'existed': path.exists()}
        if path.exists():
            original = path.read_bytes()
            backup = relative.replace('/', '-') + '.original'
            (state_dir / backup).write_bytes(original)
            entry.update(backup=backup, sha256=digest(original))
        entries.append(entry)
    plain = bbo_login_ini.make_ini([('VCOnline C++ BBO', address, port)])
    encrypted = bbo_login_ini.encrypt(plain)
    if bbo_login_ini.decrypt(encrypted) != plain:
        raise ValueError('Encrypted login configuration did not round-trip')
    manifest = {'client': str(root), 'active': True, 'configuredHash': digest(encrypted), 'files': entries}
    write_atomic(manifest_path, json.dumps(manifest, indent=2).encode('utf-8'))
    for entry in entries:
        write_atomic(root / entry['relative'], encrypted)
    print(f'BBO configured for {address}:{port}; original configurations retained in {state_dir}')


def restore(root, state_dir):
    manifest_path = state_dir / 'connection.json'
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    if manifest['client'] != str(root):
        raise ValueError('Backup belongs to a different client installation')
    if not manifest['active']:
        print('Original BBO configurations already restored')
        return
    # Validate every source and target before changing either configuration.
    for entry in manifest['files']:
        if entry['relative'] not in ['login.ini', 'voyage/login.ini']:
            raise ValueError('Invalid configuration path in backup manifest')
        path = root / entry['relative']
        allowed = [manifest['configuredHash']]
        if entry['existed']:
            backup = state_dir / entry['backup']
            if backup.parent != state_dir or digest(backup.read_bytes()) != entry['sha256']:
                raise ValueError('Original configuration backup hash mismatch')
            allowed.append(entry['sha256'])
        if path.exists() and digest(path.read_bytes()) not in allowed:
            raise ValueError(f'{path} changed after configuration; preserve that change first')
    for entry in manifest['files']:
        path = root / entry['relative']
        if entry['existed']:
            write_atomic(path, (state_dir / entry['backup']).read_bytes())
        else:
            path.unlink(missing_ok=True)
    manifest['active'] = False
    write_atomic(manifest_path, json.dumps(manifest, indent=2).encode('utf-8'))
    print('Original BBO configurations restored and verified')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['configure', 'restore'])
    parser.add_argument('client', type=Path, help='BBO installation root, containing voyage/Core.exe')
    parser.add_argument('--address', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=18300)
    args = parser.parse_args()
    root = args.client.resolve(strict=True)
    if not (root / 'voyage/Core.exe').is_file():
        parser.error('Expected the BBO installation root containing voyage/Core.exe')
    try:
        ipaddress.IPv4Address(args.address)
        if not 1 <= args.port <= 65535:
            raise ValueError('Port must be 1..65535')
        key = digest(str(root).casefold().encode('utf-8'))[:16]
        state_dir = Path(__file__).resolve().parents[1] / '.itconfig/bbo-clients' / key
        if args.action == 'configure':
            connect(root, state_dir, args.address, args.port)
        else:
            restore(root, state_dir)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
