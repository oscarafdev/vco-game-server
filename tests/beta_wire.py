"""Original beta wire client for isolated local QA; never connects to public servers."""
from collections import deque
import socket
import struct
import time

QA_IDENTITY = bytes.fromhex('2be5bda3f4edca41e22a61bc7c62ce8a1c8f93ca5cb1850231b7313e0f3a37ec')

# Synthetic local QA credential: 111111. Not an account registration or production default.
QA_PASSWORD_FIELD = bytes.fromhex('abd3565e3f4c9092e1667973e2f5fa2f39326135343964643561333330313132')

class BetaFixtureClient:
    def __init__(self, port=17301, *, account='vcotest', identity=QA_IDENTITY, password_field=QA_PASSWORD_FIELD):
        if len(identity) != 32 or (account != 'vcotest' and identity == QA_IDENTITY):
            raise ValueError('A synthetic account needs its own complete beta identity')
        if len(password_field) != 32:
            raise ValueError('A beta password field must contain 32 bytes')
        self.password_field = password_field
        self.account = account
        self.identity = identity
        self.socket = socket.create_connection(('127.0.0.1', port), timeout=10)
        self.messages = deque()
        self.body = bytearray()
        self.escape = False
        handshake = self.receive()
        assert handshake[:2] == b'\x32\0' and len(handshake) == 66
        self.send(struct.pack('<H', 6))
        self.send(struct.pack('<H', 7) + bytes(52))
        self.verification = self.receive()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        self.socket.close()

    def send(self, message):
        self.socket.sendall(message.replace(b'\xee', b'\xee\0') + b'\xee\xee')

    def receive(self, timeout=10):
        deadline = time.monotonic() + timeout
        while not self.messages:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError('Beta packet wait timed out')
            self.socket.settimeout(remaining)
            chunk = self.socket.recv(65536)
            if not chunk:
                raise ConnectionError('Connection closed during beta packet')
            for value in chunk:
                if self.escape:
                    self.escape = False
                    if value == 0xee:
                        self.messages.append(bytes(self.body))
                        self.body.clear()
                    elif value == 0:
                        self.body.append(0xee)
                    else:
                        raise ValueError('Invalid beta escape')
                elif value == 0xee:
                    self.escape = True
                else:
                    self.body.append(value)
        return self.messages.popleft()

    def login(self):
        assert self.verification[:2] == b'\x31\0' and len(self.verification) == 5130
        self.send(b'\0\0' + self.identity + self.password_field + bytes(20))
        return self.receive()

    def enter(self, slot=0):
        self.send(struct.pack('<H', 2) + bytes(16) + self.account.encode('ascii').ljust(32, b'\0') + bytes([slot]))

    def command(self, text):
        self.send(struct.pack('<H', 0x0b) + text.encode('latin1') + b'\0')

    def drain(self, quiet=.2, maximum=3):
        packets = []
        deadline = time.monotonic() + maximum
        while time.monotonic() < deadline:
            try:
                packets.append(self.receive(min(quiet, deadline - time.monotonic())))
            except TimeoutError:
                break
        return packets

    def until(self, predicate, timeout=15):
        deadline = time.monotonic() + timeout
        while True:
            packet = self.receive(max(.001, deadline - time.monotonic()))
            if predicate(packet):
                return packet
            if time.monotonic() >= deadline:
                raise TimeoutError('Expected beta response did not arrive')

    def choose(self, npc, option):
        self.send(struct.pack('<HIIH', 9, npc, 0, option))
