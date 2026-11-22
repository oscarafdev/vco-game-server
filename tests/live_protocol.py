"""Exercise isolated C++ services through the original beta wire protocol."""
import argparse
import json
import struct
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--list-port', type=int, default=17300)
parser.add_argument('--game-port', type=int, default=17301)
args = parser.parse_args()
from beta_wire import BetaFixtureClient

def receive(connection):
    return connection.receive()

def send(connection, message):
    connection.send(message)

def connect(port):
    connection = BetaFixtureClient(port)
    return connection, connection.verification

def login():
    connection = BetaFixtureClient(args.game_port)
    return connection, connection.login()

with connect(args.list_port)[0] as listing:
    pass
with login()[0] as connection:
    # Request is independent of an existing character and verifies the creation schema.
    send(connection, struct.pack('<H', 5))
    creation = receive(connection)
    assert creation[:2] == b'\x1a\0' and len(creation) > 26

connection, characters = login()
with connection:
    assert characters[:2] == b'\x01\0', characters.hex()
    name = characters[15:47].split(b'\0')[0]
    if not name:
        name = b'CppParity'
        request = struct.pack('<H', 3) + name.ljust(32, b'\0') + bytes(6) + b'\x01\x00\x01'
        send(connection, request)
        characters = receive(connection)
        assert characters[:2] == b'\x01\0' and characters[15:24] == name, characters.hex()
    send(connection, struct.pack('<H', 2) + bytes(16) + b'vcotest'.ljust(32, b'\0') + b'\0')
    messages = []
    while len(messages) < 500:
        packet = receive(connection)
        messages.append(packet)
        if packet[:3] == b'\x23\0\x1b':
            break
    assert any(p[:2] == b'\x09\0' for p in messages), 'Missing property definitions'
    assert any(p[:2] == b'\x0b\0' for p in messages), 'Missing private character state'
    assert any(p[:2] == b'\x03\0' for p in messages), 'Missing enter-scene packet'
    skill_packet = messages[-1]
    assert struct.unpack_from('<H', skill_packet, 3)[0] >= 5, 'Starter skills missing'
time.sleep(.3)
for attempt in range(20):
    connection, restored = login()
    connection.close()
    if restored[:2] == b'\x01\0':
        assert restored[15:47].split(b'\0')[0] == name
        break
    time.sleep(.1)
else:
    raise AssertionError('Account lease was not released after disconnect')
print(json.dumps({'status':'PASS','scope':'C++ isolated TCP handshake, login, creation, enter scene, starter skills, disconnect and character reconnect','character':name.decode()}))
