"""Read-only close/reconnect audit for numbered synthetic cppload accounts."""
from collections import Counter
import json
import sqlite3
import sys
import time

expected = int(sys.argv[1])
if not 1 <= expected <= 10000:
    raise SystemExit('Expected synthetic account count outside 1..10000')
accounts = {f'login:cppload{i}' for i in range(expected)}
connection = sqlite3.connect('file:/state/vconline.sqlite?mode=ro', uri=True)
deadline = time.monotonic() + 10
while True:
    leases = [row for row in connection.execute('SELECT account, expires FROM leases WHERE account LIKE ?', ('login:cppload%',))
              if row[0] in accounts]
    if not leases or time.monotonic() >= deadline:
        break
    time.sleep(.1)
records = {account: json.loads(document) for account, document in connection.execute(
    'SELECT id, document FROM accounts WHERE id LIKE ?', ('login:cppload%',)) if account in accounts}
problems = []
for account in sorted(accounts):
    document = records.get(account)
    if document is None:
        problems.append(f'Missing {account}')
        continue
    characters = document.get('Characters', [])
    if len(characters) != 1 or characters[0]['Name'] != 'Load' + account.removeprefix('login:cppload'):
        problems.append(f'Unexpected character identity {account}')
        continue
    character = characters[0]
    if character['Scene'] not in (1024001, 1024002, 1032001, 1032002):
        problems.append(f'Unexpected saved scene {account}')
    if not isinstance(character['Items'], dict) or not isinstance(character['Bags'], dict):
        problems.append(f'Missing initialized inventory {account}')
report = {'Status': 'PASS' if not leases and not problems and len(records) == expected else 'FAIL',
          'ExpectedAccounts': expected, 'DurableAccounts': len(records),
          'RemainingLeaseRecords': len(leases),
          'LiveLeaseRecords': sum(expires >= time.time() for _, expires in leases),
          'SavedScenes': dict(Counter(c['Scene'] for doc in records.values() for c in doc['Characters'])),
          'Problems': problems[:10]}
print(json.dumps(report))
raise SystemExit(0 if report['Status'] == 'PASS' else 1)
