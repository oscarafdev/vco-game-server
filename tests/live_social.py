"""Two synthetic local accounts exercise the deployed C++ services through beta TCP."""
import argparse
import json
import struct
import time
from beta_wire import BetaFixtureClient
from beta_tables import table_rows, script

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--buddy-identity', required=True, help='Offline vco-fixture-identity cppbuddy output')
args = parser.parse_args()
identity = bytes.fromhex(args.buddy_identity)

def ensure_character(client):
    packet = client.login()
    assert packet[:2] == b'\x01\0', packet.hex()
    existing = packet[15:47].split(b'\0')[0]
    if not existing:
        client.send(struct.pack('<H', 3) + b'CppBuddy'.ljust(32,b'\0') + bytes(6) + b'\x01\x00\x01')
        packet = client.receive()
        assert packet[:2] == b'\x01\0', packet.hex()
        existing = packet[15:47].split(b'\0')[0]
    assert existing == b'CppBuddy', existing

def has_friend(packets, state):
    return any(['CppBuddy',state] in (table_rows(packet,'Friends') or []) for packet in packets)

with BetaFixtureClient() as first, BetaFixtureClient(account='cppbuddy',identity=identity) as second:
    assert first.login()[:2] == b'\x01\0'
    first.enter()
    first_packets = first.drain(maximum=5)
    ensure_character(second)
    second.enter()
    second.drain(maximum=5)
    first_packets += first.drain()
    first.command('AddFriend CppBuddy')
    first_packets += first.drain()
    assert has_friend(first_packets,3), 'Original friend online bits missing'
    first.command('TeamInvite CppBuddy')
    question = second.until(lambda p: script(p) is not None and script(p).startswith('ShowQBox '))
    assert script(question) == 'ShowQBox CppParity invites you to join a team.\bTeam 1\bTeam 0'
    second.command('Team 1')
    first_team = first.until(lambda p: len(table_rows(p,'Team') or []) == 2)
    second_team = second.until(lambda p: len(table_rows(p,'Team') or []) == 2)
    assert table_rows(first_team,'Team') == table_rows(second_team,'Team')
    assert [row[0] for row in table_rows(first_team,'Team')] == ['CppParity','CppBuddy']
    second.command('RemoveBlacklist CppParity')
    second.drain()
    first.command('c5 CppBuddy Mensaje de QA')
    delivered = second.until(lambda p: (script(p) or '').startswith('c 5 CppParity '))
    assert script(delivered).endswith('Mensaje de QA')
    first.until(lambda p: script(p) == 'c 0 CppBuddy Mensaje de QA')
    second.command('AddBlacklist CppParity')
    second.drain()
    time.sleep(1.1)  # Original whisper interval, not a polling workaround.
    first.command('c5 CppBuddy Bloqueado QA')
    first.until(lambda p: script(p) == 'c 0 CppBuddy Bloqueado QA')
    assert not any((script(p) or '').endswith('Bloqueado QA') for p in second.drain())
    first.command('SendMoney CppBuddy 5')
    first.until(lambda p: p[:2] == b'\x15\0' and b'You sent 5 gold to CppBuddy.' in p)
    second.until(lambda p: p[:2] == b'\x15\0' and b'CppParity sent you 5 gold.' in p)
    second.command('FallOut')
    first.until(lambda p: p[:2] == b'\x15\0' and b'The team has been disbanded.' in p)

time.sleep(.5)
with BetaFixtureClient() as reconnect:
    assert reconnect.login()[:2] == b'\x01\0'
    reconnect.enter()
    packets = reconnect.drain(maximum=5)
    assert has_friend(packets,2), 'Friend list/online state did not survive reconnect'
print(json.dumps({'status':'PASS','scope':'deployed beta TCP: two accounts, durable friends, native team consent, private chat/blacklist, atomic money, leave and reconnect'}))
