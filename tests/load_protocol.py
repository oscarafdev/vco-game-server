"""Local synthetic beta-wire load; use a separate Compose project and state volume."""
import argparse
import asyncio
from collections import Counter
import ipaddress
import json
import math
from pathlib import Path
import re
import struct
import time

SCENES = (1024001, 1024002, 1032001, 1032002)
LINKS = json.loads((Path(__file__).resolve().parents[1] / 'data/contracts/scene-links.json').read_text())['Links']
ARRIVALS = {scene: next((row['TargetX'], row['TargetZ']) for row in LINKS if row['TargetScene'] == scene)
            for scene in SCENES}
WHERE = re.compile(rb'scene (\d+) at (-?[\d.]+), (-?[\d.]+)')


def frame(body):
    return body.replace(b'\xee', b'\xee\0') + b'\xee\xee'


def statistics(values):
    values = sorted(values)
    if not values:
        return {'Count': 0}
    return {'Count': len(values), 'Mean': sum(values) / len(values),
            **{name: values[math.ceil(len(values) * fraction) - 1]
               for name, fraction in [('P50', .50), ('P95', .95), ('P99', .99)]},
            'Maximum': values[-1]}


class Client:
    def __init__(self, index, fixture, args):
        self.index, self.fixture, self.args = index, fixture, args
        self.scene = SCENES[index % len(SCENES)]
        self.reader = self.writer = self.task = None
        self.waiters = []
        self.bytes = self.packets = 0
        self.ready = self.closing = False
        self.error = None
        self.anchor = None
        self.latencies = []
        self.enter_ms = 0
        self.movement_seen = False

    def expect(self, predicate):
        future = asyncio.get_running_loop().create_future()
        self.waiters.append((future, predicate))
        return future

    async def wait(self, future, timeout=15):
        try:
            return await asyncio.wait_for(future, timeout)
        finally:
            self.waiters = [(f, p) for f, p in self.waiters if f is not future]

    async def read(self):
        buffer = b''
        try:
            while data := await self.reader.read(65536):
                self.bytes += len(data)
                buffer += data
                while (end := buffer.find(b'\xee\xee')) >= 0:
                    packet = buffer[:end].replace(b'\xee\0', b'\xee')
                    buffer = buffer[end + 2:]
                    self.packets += 1
                    for future, predicate in list(self.waiters):
                        if not future.done() and predicate(packet):
                            future.set_result(packet)
                            break
                if len(buffer) > 4 * 1024 * 1024:
                    raise ValueError('Invalid oversized beta frame')
            if not self.closing:
                self.error = 'Unexpected TCP close'
        except (ConnectionError, ValueError, OSError) as error:
            if not self.closing:
                self.error = str(error)
        finally:
            for future, _ in self.waiters:
                if not future.done():
                    if self.closing:
                        future.cancel()
                    else:
                        future.set_exception(ConnectionError(self.error or 'TCP read stopped'))

    async def send(self, packet):
        self.writer.write(frame(packet))
        await self.writer.drain()

    async def request(self, packet, predicate):
        future = self.expect(predicate)
        await self.send(packet)
        return await self.wait(future)

    @staticmethod
    def command(text):
        return struct.pack('<H', 0x0b) + text.encode('ascii') + b'\0'

    async def where(self):
        start = time.perf_counter()
        packet = await self.request(self.command('/where'),
                                    lambda p: p[:2] == b'\x15\0' and WHERE.search(p))
        match = WHERE.search(packet)
        if int(match[1]) != self.scene:
            raise ValueError('Character changed from assigned original scene')
        if self.anchor is None:
            self.anchor = float(match[2]), float(match[3])
        elif math.hypot(float(match[2]) - self.anchor[0], float(match[3]) - self.anchor[1]) > .05:
            self.movement_seen = True
        return (time.perf_counter() - start) * 1000

    async def begin(self):
        start = time.perf_counter()
        self.reader, self.writer = await asyncio.open_connection(self.args.host, self.args.game_port)
        handshake = self.expect(lambda p: p[:2] == b'\x32\0')
        self.task = asyncio.create_task(self.read())
        await self.wait(handshake)
        await self.send(struct.pack('<H', 6))
        await self.request(struct.pack('<H', 7) + bytes(52), lambda p: p[:2] == b'\x31\0')
        account = self.fixture['account']
        characters = await self.request(b'\0\0' + bytes.fromhex(self.fixture['identity']) + bytes(52),
                                        lambda p: p[:2] in (b'\x01\0', b'\0\0'))
        if characters[:2] != b'\x01\0':
            raise ValueError('Native authentication refused synthetic account')
        name = characters[15:47].split(b'\0')[0]
        expected = ('Load' + account.removeprefix('cppload')).encode('ascii')
        if not name:
            characters = await self.request(struct.pack('<H', 3) + expected.ljust(32, b'\0') + bytes(6) + b'\x01\x00\x01',
                                             lambda p: p[:2] == b'\x01\0')
            name = characters[15:47].split(b'\0')[0]
        if name != expected:
            raise ValueError('Fixture account has an unexpected character; refusing to modify it')
        await self.request(struct.pack('<H', 2) + bytes(16) + account.encode('ascii').ljust(32, b'\0') + b'\0',
                           lambda p: p[:2] == b'\x03\0')
        await self.request(self.command(f'/go {self.scene}'),
                           lambda p: len(p) >= 18 and p[:2] == b'\x03\0' and struct.unpack_from('<I', p, 14)[0] == self.scene)
        # Stage at an exported original entrance, rather than the GM helper's first walkable triangle.
        # This affects synthetic QA avatars only; the server's game rules and spawn definitions are unchanged.
        x, z = ARRIVALS[self.scene]
        await self.send(self.command(f'/tp {x} {z}'))
        await self.where()
        self.ready = True
        self.enter_ms = (time.perf_counter() - start) * 1000

    async def exercise(self, until):
        await asyncio.sleep((self.index % 20) * .01)
        moving = self.index < round(self.args.clients * self.args.movement_fraction)
        turn = 0
        try:
            while time.monotonic() < until and not self.error:
                if moving:
                    x, z = self.anchor
                    await self.send(struct.pack('<Hff', 0x12, x + (1 if turn % 2 else -1), z))
                    turn += 1
                self.latencies.append(await self.where())
                await asyncio.sleep(self.args.ping_interval)
        except (ConnectionError, TimeoutError, ValueError, OSError) as error:
            self.error = str(error)

    async def close(self):
        self.closing = True
        if self.writer:
            self.writer.close()
            try:
                await self.writer.wait_closed()
            except (ConnectionError, OSError):
                pass
        if self.task:
            await self.task


async def run(args):
    fixtures = [json.loads(line) for line in Path(args.manifest).read_text().splitlines() if line.strip()]
    if args.clients < 1 or args.clients > len(fixtures):
        raise ValueError('Manifest does not contain the requested client count')
    fixtures = fixtures[:args.clients]
    for item in fixtures:
        account = item['account']
        if not account.startswith('cppload') or not account.removeprefix('cppload').isdigit() or len(bytes.fromhex(item['identity'])) != 32:
            raise ValueError('Load testing accepts only numbered cppload synthetic identities')
    if len({item['account'] for item in fixtures}) != len(fixtures):
        raise ValueError('Every connection must own a distinct synthetic account')
    clients = [Client(i, fixture, args) for i, fixture in enumerate(fixtures)]
    semaphore = asyncio.Semaphore(args.concurrency)
    ramp_start = time.monotonic()
    completed = 0

    async def enter(client):
        nonlocal completed
        async with semaphore:
            try:
                await client.begin()
            except (ConnectionError, TimeoutError, ValueError, OSError) as error:
                client.error = str(error)
            completed += 1
            if completed % 100 == 0 or completed == len(clients):
                print(json.dumps({'phase': 'ramp', 'attempted': completed,
                                  'ready': sum(c.ready and not c.error for c in clients)}), flush=True)

    lag = []
    try:
        await asyncio.gather(*(enter(client) for client in clients))
        ramp_seconds = time.monotonic() - ramp_start
        ready = [client for client in clients if client.ready and not client.error]
        until = time.monotonic() + args.duration
        print(json.dumps({'phase': 'steady', 'clients': len(ready), 'seconds': args.duration,
                          'scenes': dict(Counter(c.scene for c in ready))}), flush=True)

        async def observe_generator():
            while time.monotonic() < until:
                target = time.monotonic() + .1
                await asyncio.sleep(.1)
                lag.append(max(0, (time.monotonic() - target) * 1000))

        await asyncio.gather(observe_generator(), *(client.exercise(until) for client in ready))
        errors = [c.error for c in clients if c.error]
        moving = [c for c in ready if c.index < round(args.clients * args.movement_fraction)]
        verified = sum(c.movement_seen for c in moving)
        report = {'Status': 'PASS' if len(ready) == args.clients and not errors and verified == len(moving) else 'FAIL',
                  'Scope': 'Local beta TCP, original authentication/character creation, two-zone original land scenes, native movement and read-only position commands',
                  'RequestedClients': args.clients, 'ReadyClients': len(ready), 'UnexpectedFailures': len(errors),
                  'Scenes': dict(Counter(c.scene for c in ready)), 'SteadySeconds': args.duration,
                  'RampSeconds': ramp_seconds, 'RampConcurrency': args.concurrency,
                  'RequestedMovementFraction': args.movement_fraction,
                  'MovementCommandClients': len(moving), 'VerifiedMovingClients': verified,
                  'ArrivalSource': 'data/contracts/scene-links.json original TargetX/TargetZ',
                  'PingIntervalSeconds': args.ping_interval,
                  'EntryMilliseconds': statistics([c.enter_ms for c in ready]),
                  'CommandRoundtripMilliseconds': statistics([value for c in ready for value in c.latencies]),
                  'GeneratorEventLoopLagMilliseconds': statistics(lag),
                  'ReceivedBytes': sum(c.bytes for c in clients), 'ReceivedPackets': sum(c.packets for c in clients),
                  'FirstErrors': errors[:10]}
        Path(args.output).parent.mkdir(parents=True, exist_ok=True)
        Path(args.output).write_text(json.dumps(report, indent=2), encoding='utf-8')
        print(json.dumps(report), flush=True)
        return 0 if report['Status'] == 'PASS' else 1
    finally:
        await asyncio.gather(*(client.close() for client in clients), return_exceptions=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', default='127.0.0.1')
    parser.add_argument('--game-port', type=int, default=18301)
    parser.add_argument('--manifest', required=True)
    parser.add_argument('--clients', type=int, default=1000)
    parser.add_argument('--concurrency', type=int, default=32)
    parser.add_argument('--duration', type=float, default=30)
    parser.add_argument('--ping-interval', type=float, default=2)
    parser.add_argument('--movement-fraction', type=float, default=.25)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    if not ipaddress.ip_address(args.host).is_loopback:
        parser.error('This QA workload connects only to a local isolated deployment')
    if not (1 <= args.concurrency <= 128 and 1 <= args.clients <= 10000 and 10 <= args.duration <= 600
            and 0 <= args.movement_fraction <= 1 and args.ping_interval >= .5):
        parser.error('Invalid workload bounds')
    raise SystemExit(asyncio.run(run(args)))
