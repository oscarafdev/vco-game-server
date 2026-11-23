"""List observed protocol gaps from Docker or local service catalogs. Standard library only."""
import argparse
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--docker', action='store_true')
    source.add_argument('--directory', type=Path)
    parser.add_argument('--json', action='store_true', dest='as_json')
    parser.add_argument('--reason', action='append', help='Include only these reasons; repeat for multiple reasons')
    args = parser.parse_args()
    catalogs, problems = [], []
    if args.docker:
        config = subprocess.run(['docker', 'compose', 'config', '--format', 'json'],
                                cwd=Path(__file__).resolve().parents[1], capture_output=True, text=True, check=True)
        for service, definition in json.loads(config.stdout)['services'].items():
            command = definition.get('command', [])
            if '--role' not in command:
                continue
            role = command[command.index('--role') + 1]
            if role not in ['gateway', 'auth', 'zone', 'social']:
                continue
            name = command[command.index('--zone') + 1] if '--zone' in command else role
            result = subprocess.run(['docker', 'compose', 'exec', '-T', service, 'cat',
                                     f'/diagnostics/{name}.catalog.json'],
                                    cwd=Path(__file__).resolve().parents[1], capture_output=True, text=True)
            if result.returncode:
                problems.append({'Source': name, 'Status': 'catalog_not_available', 'Detail': result.stderr.strip()})
                continue
            catalogs.append(json.loads(result.stdout))
    else:
        for path in sorted(args.directory.glob('*.catalog.json')):
            catalogs.append(json.loads(path.read_text(encoding='utf-8')))
    rows = []
    for catalog in catalogs:
        for issue in catalog.get('Issues', {}).values():
            rows.append({'Source': catalog['Source'], **issue})
        for field in ['DroppedEvents', 'UncataloguedEvents', 'WriteErrors']:
            if catalog.get(field, 0):
                problems.append({'Source': catalog['Source'], 'Status': field, 'Count': catalog[field]})
    rows.sort(key=lambda row: (-row['Count'], row['Source'], row['Kind'], row['Code']))
    if args.reason:
        rows = [row for row in rows if row['Reason'] in args.reason]
    if args.as_json:
        print(json.dumps({'Issues': rows, 'Diagnostics': problems}, indent=2, ensure_ascii=False))
        return
    print('COUNT  SOURCE       KIND         CODE                         REASON')
    for row in rows:
        code = json.dumps(str(row['Code']), ensure_ascii=False)[1:-1]
        if row['Kind'] == 'packet' and row.get('LastSample', {}).get('OpcodeHex'):
            code = f'{row["LastSample"]["OpcodeHex"]} ({code})'
        print(f'{row["Count"]:5}  {row["Source"]:12} {row["Kind"]:12} {code:28} {row["Reason"]}')
    print(f'\n{len(rows)} observed issue signatures. See --json for samples and first/last timestamps.')
    for problem in problems:
        print('Diagnostics:', json.dumps(problem, ensure_ascii=False))


if __name__ == '__main__':
    main()
