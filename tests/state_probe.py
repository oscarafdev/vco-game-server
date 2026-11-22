"""Read only a named QA account from the isolated Docker volume."""
import json
import sqlite3
import sys

connection = sqlite3.connect('file:/state/vconline.sqlite?mode=ro', uri=True)
row = connection.execute('SELECT revision, document FROM accounts WHERE id=?', (sys.argv[1],)).fetchone()
if row is None:
    raise SystemExit('QA account not found')
document = json.loads(row[1])
if sys.argv[1] == 'social:guilds':
    print(json.dumps({'revision': row[0], 'guilds': document.get('Guilds', [])}, ensure_ascii=False))
    raise SystemExit(0)
print(json.dumps({'revision': row[0], 'characters': [
    {key: character.get(key) for key in ('Name', 'Guild', 'Money', 'Scene', 'Position', 'Prologue', 'Shortcuts', 'Bags', 'Items', 'Skills', 'LearnedSkills', 'SkillExperience', 'PendingLoot', 'ShipHull', 'ShipSail', 'Sailors', 'SailorsWounded', 'CannonsLeft', 'CannonsRight', 'Ammunition', 'ShipRecovery', 'VisitedOcean', 'Letters', 'Parcels', 'Warehouse', 'Pet', 'Rank', 'Titles')}
    for character in document['Characters']
]}, ensure_ascii=False))
