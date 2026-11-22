"""Read native table rows using the checked-in C# schema export."""
import json
from pathlib import Path
import struct

SCHEMAS = {entry['Name']: entry for entry in json.loads((Path(__file__).resolve().parents[1] / 'data/contracts/tables.json').read_text())}

def table_rows(packet, name):
    schema = SCHEMAS[name]
    if len(packet) < 5 or packet[:3] != struct.pack('<HB', 0x23, schema['Id']):
        return None
    count = struct.unpack_from('<H', packet, 3)[0]
    offset = 5
    rows = []
    for _ in range(count):
        row = []
        for column in schema['Columns']:
            kind = column['Type']
            if kind in ('String', 'LongString'):
                fmt = '<B' if kind == 'String' else '<H'
                length = struct.unpack_from(fmt, packet, offset)[0]
                offset += struct.calcsize(fmt)
                row.append(packet[offset:offset + length].decode('latin1'))
                offset += length
            else:
                fmt = {'U8':'<B', 'U16':'<H', 'U32':'<I', 'Float':'<f'}[kind]
                row.append(struct.unpack_from(fmt, packet, offset)[0])
                offset += struct.calcsize(fmt)
        rows.append(row)
    if offset != len(packet):
        raise AssertionError(f'Unexpected trailing bytes in {name}')
    return rows

def script(packet):
    if len(packet) >= 11 and packet[:2] == b'\x1b\0':
        return packet[10:].split(b'\0', 1)[0].decode('latin1')
    return None
