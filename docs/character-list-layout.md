# Original beta character-list layout

This contract describes the supported VCO 1.21 beta's character-list decoder.
It does not assign gameplay meanings to fields whose meaning is unresolved.

The server sends packet `0x0001`, with two character records and a 92-byte
record stride. The first character name begins at packet offset `0x0f`.
The current complete packet is 199 bytes.

Offsets below are relative to the first byte of each character's name:

| Wire offset | Size | Native record offset | Verified use |
| --- | --- | --- | --- |
| `0x00` | 32 | `0x00` | Character name, copied as text |
| `0x20` | 16 | `0x28` | Second text field; gameplay meaning unresolved |
| `0x30` | 4 | `0x50` | Copied 32-bit value; gameplay meaning unresolved |
| `0x34` | 40 | `0x54` | Ten appearance words |

The native record is 124 bytes. `GameProj.dll` copies each text field with
`strncpy`, then adds terminators at native offsets `0x20` and `0x38`.
Its stack record also contains gaps that are not initialized by this decoder.
In particular, the twenty bytes between native offsets `0x40` and `0x53`
must not be interpreted as five character statistics: only the last four
bytes are populated by the scalar copy. A memory dump containing other values
in those gaps is not evidence of additional server fields.

The native event has eight header bytes followed by the two records. The
original login handler copies this data to its local selection state; the
first name is at login-object offset `0x15138`, the second text at `0x15160`,
the scalar at `0x15188`, and appearance at `0x1518c`.

## Implementation evidence

The original `GameProj.dll` SHA-256 is
`5507B3415A21A4361925974A72166FBCCB2CBF3E11F848A846B1C438D4F078F4`.
Its packet handler `0x10006960`, case `1`, performs the following operations:

- `0x10006ab1`–`0x10006abf`: copies 32 bytes from wire `+0x0f`.
- `0x10006ac4`–`0x10006ada`: copies 16 bytes from wire `+0x2f`.
- `0x10006adf`–`0x10006aea`: copies the scalar from wire `+0x3f`.
- `0x10006af1`–`0x10006b06`: copies ten appearance words from wire `+0x43`.
- `0x10006b08`–`0x10006b19`: passes the normalized data to the original event
  dispatcher, which emits event `0x3eb`.

These instruction addresses describe the original image at its preferred
base. They are evidence references, not addresses to use without rebasing.

## Supported information and remaining questions

The local client compatibility correction displays the verified selected
character name. It also restores the original creation biographies from
`playerintro.ini`, which are a separate UI route.

The original beta's occupied-slot information routine returns without
formatting a detailed profile. Existing name/level labels in resources do not
establish the scalar's meaning or an original level formula. The BBO branch's
different packet and sum of skill levels do not establish that formula for
this beta either.

The C++ writer therefore leaves the unresolved text/value fields at their
existing zero values. No level, guild, city, profession or statistics are
inferred from them. Completing the detailed profile requires matching
original behavior or protocol evidence that identifies these fields and
their source values. No additional profile request was found in the inspected
native selection handlers.
