"""Local beta TCP guild QA, using five named synthetic accounts and source GM setup commands."""
import argparse
from contextlib import ExitStack
import json
from pathlib import Path
import struct
import time
from beta_wire import BetaFixtureClient
from beta_tables import script, table_rows

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--identities',required=True,help='JSON array of synthetic account/name/offline identity fixtures')
args=parser.parse_args()
fixtures=json.loads(Path(args.identities).read_text(encoding='utf-8-sig'))
assert len(fixtures)==5 and [f['account'] for f in fixtures]==[f'guildqa{i}' for i in range(5)]
GUILD='CppMarineros'

def ensure_character(client,name):
    packet=client.login()
    assert packet[:2]==b'\x01\0',packet.hex()
    existing=packet[15:47].split(b'\0')[0]
    if not existing:
        client.send(struct.pack('<H',3)+name.encode('ascii').ljust(32,b'\0')+bytes(6)+b'\x01\0\x01')
        packet=client.receive()
        assert packet[:2]==b'\x01\0',packet.hex()
        existing=packet[15:47].split(b'\0')[0]
    assert existing==name.encode('ascii'),existing

def until_script(client,predicate):
    return script(client.until(lambda packet: script(packet) is not None and predicate(script(packet))))

def detail(client):
    return until_script(client,lambda text:text.startswith('ConsDetail ')).removeprefix('ConsDetail ').split('\b')

def native_command(client,text):
    client.command(text)
    return client.drain(maximum=3)

with ExitStack() as stack:
    clients=[]
    initial=[]
    for fixture in fixtures:
        client=stack.enter_context(BetaFixtureClient(account=fixture['account'],identity=bytes.fromhex(fixture['identity'])))
        ensure_character(client,fixture['name'])
        client.enter()
        initial.append(client.drain(maximum=5))
        client.command('/go 1024001')
        client.command('/tp 48 -53')
        client.command('/where')
        client.until(lambda packet:packet[:2]==b'\x15\0' and b'scene 1024001 at 48.0, -53.0' in packet)
        clients.append(client)
    leader,recruit,*supporters=clients
    # Only this fixture's own previously-created guild may be reset on an explicit rerun.
    existing=initial[0]+leader.drain()
    if any((script(p) or '').startswith('ConsDetail ') and GUILD in script(p) for p in existing):
        leader.command('ConsDismiss')
        leader.until(lambda p:p[:2]==b'\x15\0' and f'The guild {GUILD} has been disbanded.'.encode() in p)
    for client in clients:client.drain()
    leader.command('/money 100010')
    leader.command('/exp SKILL_HAND 1000000')
    leader.command('/where')
    leader.until(lambda p:p[:2]==b'\x15\0' and b'scene 1024001 at 48.0, -53.0' in p)
    for fixture,client in zip(fixtures[1:],clients[1:]):
        leader.command('TeamInvite '+fixture['name'])
        question=until_script(client,lambda text:text.startswith('ShowQBox '))
        assert question==f'ShowQBox CppGuildA invites you to join a team.\bTeam 1\bTeam 0',question
        client.command('Team 1')
        count=fixtures.index(fixture)+1
        leader.until(lambda p:len(table_rows(p,'Team') or [])==count)
    print('PASS: source native team consent formed the required five-player founding team.',flush=True)
    for client in clients:client.drain()
    leader.command('/talk 103')
    leader.drain()
    leader.choose(103,201)
    assert until_script(leader,lambda text:text=='ShowCreateCons')=='ShowCreateCons'
    leader.command(f'CreateCons {GUILD} 7 Navegar juntos')
    fields=detail(leader)
    assert fields[3]==GUILD and fields[4:7]==['1','20','100000'],fields
    leader.until(lambda p:p[:2]==b'\x15\0' and f'You founded the guild {GUILD} for 100000 silver coins.'.encode() in p)
    print('PASS: original guild official, source skill/team/fee checks and native creation/detail packets.',flush=True)
    for client in clients:client.drain()
    recruit.command(f'JoinCons {GUILD}')
    recruit.until(lambda p:p[:2]==b'\x15\0' and f'Your application was sent to {GUILD}.'.encode() in p)
    leader.until(lambda p:(script(p) or '')=='ConsAllApplicant 1\bCppGuildB')
    leader.command('ProcessConsApply CppGuildB 1')
    fields=detail(recruit)
    assert fields[3]==GUILD and fields[4]=='2',fields
    for client in clients:client.drain()
    leader.command('c6 Flota de prueba')
    assert until_script(recruit,lambda t:t.startswith('c 6 CppGuildA ')).endswith('Flota de prueba')
    assert not any((script(p) or '').endswith('Flota de prueba') for p in supporters[0].drain())
    recruit.command('c7 Aviso sin permiso')
    recruit.until(lambda p:p[:2]==b'\x15\0' and b'Only the leader and vice leaders post guild bulletins.' in p)
    for client in clients:client.drain()
    leader.command('SetConsDuty CppGuildB 3')
    recruit.until(lambda p:p[:2]==b'\x15\0' and b'CppGuildB is now vice leader of the guild.' in p)
    recruit.command('ApplyConsDept Nautica Primera flota')
    leader.until(lambda p:(script(p) or '')=='ShowCreateDept CppGuildB\bNautica\bPrimera flota')
    leader.command('CreateConsDept Nautica CppGuildB 1')
    recruit.until(lambda p:p[:2]==b'\x15\0' and b'The department Nautica was founded under CppGuildB.' in p)
    print('PASS: persistent application/acceptance, member-only guild chat, bulletin permissions and original departments.',flush=True)

time.sleep(.5)
with BetaFixtureClient(account=fixtures[0]['account'],identity=bytes.fromhex(fixtures[0]['identity'])) as reconnect:
    ensure_character(reconnect,fixtures[0]['name'])
    reconnect.enter()
    fields=detail(reconnect)
    assert fields[3]==GUILD and fields[4:7]==['2','20','100000'],fields
print(json.dumps({'status':'PASS','guild':GUILD,'scope':'deployed original beta TCP: five synthetic accounts, NPC founding, atomic fee, applications, roles, department, private guild chat and reconnect'}))
