"""Compatibility patches for the original Voyage Century Online beta 1.21 client.

Usage (Python 3, standard library only):
    python scripts/client_compat.py status  [--client ../Client/voyage]
    python scripts/client_compat.py apply   [--client ../Client/voyage]
    python scripts/client_compat.py restore [--client ../Client/voyage]

Patches:
  dx8-no-resolution-prompt
    DX8Render.dll asks "Current resolution is different from default setting,
    do you want to change resolution to default setting?" on every start when
    the desktop is not 1024x768, and answering Yes switches the whole desktop.
    The patch skips both MessageBoxA calls that show that prompt (Core.INI
    [DX8RENDER] key 5) and continues exactly as if No had been chosen. The
    four relocated bytes of each call are left untouched.

`apply` keeps the original as <file>.orig and refuses to touch a file whose
SHA-256 is neither the original nor the patched build.
"""
import argparse
import hashlib
import shutil
import sys
from pathlib import Path

PATCHES = [
    {
        "name": "dx8-no-resolution-prompt",
        "file": "DLL/DX8Render.dll",
        "original": "0A55CA6C4A4169B513DD56EE9C6E5AC0B13B5B0AF3D1166E9FEC9B287F62EC5D",
        "patched": "97B0E935E719C490C82D93A20287610CA82F331C265FBD0DC6D7DA9C2B30D000",
        # push MB_YESNO; push caption; push text; push hwnd
        #   -> xor eax, eax; jmp short over "call [MessageBoxA]"; nop
        "edits": [
            (0xB4B2, "6a 04 51 50 52", "31 c0 eb 07 90"),
            (0xB603, "6a 04 51 50 52", "31 c0 eb 07 90"),
        ],
    },
]


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()


def state(client, patch):
    path = client / patch["file"]
    if not path.exists():
        return path, "missing"
    digest = sha256(path)
    if digest == patch["original"]:
        return path, "original"
    if digest == patch["patched"]:
        return path, "patched"
    return path, "unknown"


def apply(client, patch):
    path, current = state(client, patch)
    if current == "patched":
        return f"{patch['name']}: already applied"
    if current != "original":
        raise SystemExit(f"{patch['name']}: {path} is {current}; refusing to patch")
    data = bytearray(path.read_bytes())
    for offset, old, new in patch["edits"]:
        old_bytes, new_bytes = bytes.fromhex(old), bytes.fromhex(new)
        if data[offset:offset + len(old_bytes)] != old_bytes:
            raise SystemExit(f"{patch['name']}: unexpected bytes at {offset:#x}")
        data[offset:offset + len(new_bytes)] = new_bytes
    if hashlib.sha256(data).hexdigest().upper() != patch["patched"]:
        raise SystemExit(f"{patch['name']}: patched result does not match the expected hash")
    backup = path.with_name(path.name + ".orig")
    if not backup.exists():
        shutil.copy2(path, backup)
    path.write_bytes(data)
    return f"{patch['name']}: applied (original kept as {backup.name})"


def restore(client, patch):
    path, current = state(client, patch)
    if current == "original":
        return f"{patch['name']}: already original"
    backup = path.with_name(path.name + ".orig")
    if not backup.exists() or sha256(backup) != patch["original"]:
        raise SystemExit(f"{patch['name']}: no verified backup at {backup}")
    shutil.copy2(backup, path)
    return f"{patch['name']}: restored"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("action", choices=["status", "apply", "restore"])
    parser.add_argument("--client", type=Path,
                        default=Path(__file__).resolve().parent.parent.parent / "Client" / "voyage",
                        help="client folder that contains Core.exe (default: ../Client/voyage)")
    args = parser.parse_args()
    if not (args.client / "Core.exe").exists():
        raise SystemExit(f"Core.exe not found in {args.client}")
    for patch in PATCHES:
        if args.action == "status":
            print(f"{patch['name']}: {state(args.client, patch)[1]}")
        elif args.action == "apply":
            print(apply(args.client, patch))
        else:
            print(restore(args.client, patch))


if __name__ == "__main__":
    sys.exit(main())
