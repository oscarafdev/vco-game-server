# Original-client character appearance

The supported Voyage Century Online 1.21 beta uses two player rigs:
`3001001` (`man` / `mainman`) and `3001002` (`woman` / `mainwoman`).
The character creation catalog is `data/game/creation.json`. Face families
`3101xxx` and `3102xxx` identify appearance groups, not sex. Native portraits
alternate male and female within each group. Female face IDs are `3101002`,
`3101004`, `3101006`, `3101008`, `3102002`, `3102004`, and `3102006`.

Both body families also contain both sexes. The original login scene pairs
the male rig with `3401001` / `3402001`, and the female rig with `3401002` /
`3402002`. Equipment must select `WearModel` / `WearModelF` from the rig,
independently of the body or clothing ID prefix.

The server preserves a selected face and resolves compatible rig and base
body entries from the catalog. Existing incompatible characters receive the
same correction during world entry; the regular account save persists it.
The character selection packet projects the correction before world entry
without modifying the account. Compatible body variants, hair, hair color,
inventory and progression are retained.

Native resource references, relative to `voyage/resource`:

- `ini/objects/3001001.ini` and `3001002.ini`: rig and animation identities.
- `ini/scenes/Login.ini`, sections `Role0` through `Role3`: original rig/body pairs.
- `TEXTURES/interface/icon/310*.tga.tx`: original face portraits.
- `ini/objects/310*.ini` and their model/texture references: head assets.

The historical C# packet fixture for creation has corrected sex flags. The
character-list fixture also corrects the incompatible female record's body.
These appearance fixtures intentionally differ from the former C# output.
The creation fixture also supplies the original birthplace description keys.

## Client-side limitations under investigation

The original `Login.dll` matches the unmodified 1.21 installer (SHA-256
`c39f7ae64afa9f90ac44ea4cff8099ef858f4e5326ca1fb073ec768057627ec7`).
Its selection text routine at `0x1001fc00` clears three text controls for an
empty slot, but returns without populating them for an occupied slot.
Another native path at `0x1001d15f` populates the two slot name controls.
The local `beta-login-information` correction now populates the information
control with the selected slot's verified name and hides it for empty slots.
Level and detailed statistics still require original evidence. The inspected
native selection handlers (`0x465` / `0x466`)
call this routine and return; the routine returns immediately for an occupied
slot. Its five explicit field references in the scanned `.text` range belong
to construction, destruction, initialization and clearing. This does not prove
that every client version behaves alike or establish a missing server reply.

The same correction makes the original `playerintro.ini` biography visible
during actor choice. The native biography control previously belonged to the
hidden customization frame. The correction uses the native parent-change
method to attach it to the active actor-choice root, restoring its original
parent on exit. Text, positions and model-selection loading remain native;
no biography is shown until an actor is selected. Advancing to customization
and returning retain the selected biography.

The correction is local client compatibility, with hash-checked installation
and restoration through the existing client scripts. Corrected Login.dll
SHA-256: `EED58CBAE8927E025191D9354492401F5C90DCB529CA32062CB90B1B961064C8`.
This does not complete the detailed character profile or change server packets.

The [character-list contract](character-list-layout.md) documents the matching
beta decoder's verified text, scalar and appearance fields. Its internal
padding must not be interpreted as additional character statistics.

## Birthplace descriptions and creation skills

The server sends each birthplace as its original name key and description key
from `resource/ini/window/city.ini`, section `Other_00000198`. `Login.dll` reads
the low byte of the second word when a city is selected. A zero second word
previously produced an empty description. The ten original cities retain their
order and identifiers; the selected character stores the numeric city ID.

The original creation skill list uses `control.ini` section `Other_00000532`.
Its work rectangle extended to 292 pixels while its matching `draw.ini` rectangle
ends at 200. The local `beta-creation-list-layout` compatibility patch aligns the
work area with that original 200-pixel boundary. It preserves all seven skills,
their 48-pixel row height and the existing scrollbar. The compatibility manifest
checks the complete file hash and supports restoration without changing the
file encoding or other controls.

Original-client validation on 2026-11-23 confirmed the Athens and Lisbon texts,
the first four skill rows and the final four rows after dragging the scrollbar.
A dedicated QA character created with Athens retained numeric city ID `13`,
appearance, skills, inventory, scene, position and prologue state after closing
the client and reconnecting through a fresh process.

## Birthplace map sprites

The original English `interface/loginjm4.tga.tx` atlas contains complete city
names and location pins. Several `draw.ini` source rectangles selected parts
of adjacent cells, causing truncated or mixed names. The local compatibility
patch `beta-creation-city-sprites` corrects the twenty default/hover rectangles
for the ten existing cities. It preserves the texture, city identifiers,
descriptions and positions from `control.ini`.

The compatibility installer checks both the drawing configuration and its
required atlas identity. Restoration remains available if the atlas has changed.
Original-client validation on 2026-11-23 confirmed all ten names and each city's
description after selection. No character was created during this check, and
all fifteen account documents and revisions remained unchanged.

## Scaled static-model clipping

The creation camera's disappearing heads were reproduced with compatible
appearance IDs and with both Direct3D 8 and the normal Direct3D 9Ex conversion.
The original Model.dll incorrectly transformed the distance of a clipping
plane for scaled static meshes. Animated body parts followed a different path.

For a world transform `world = local * A + translation`, the corrected plane is
`n_local = A * n_world`, `d_local = d_world - dot(n_world, translation)`.
The native normal calculation remains intact. Four clipping planes, depth
testing, animation, models and textures remain enabled.

The local original-client compatibility manifest includes `beta-model-frustum`
with reversible byte changes and corrected PE relocations. Original Model.dll
SHA-256: `BB2B5334975466B4A181C77DD19CF5C372B957AB7A6313D9A2B43FB576D9B602`;
corrected: `F56FA10D0182FAB17F134229395744E411F3F47BA1DFEF01129B1869974DC361`.
The original was compared byte for byte with the 1.21 installer.

On 2026-11-23, a fresh original-client process confirmed visible male and female
heads in creation, during camera approach and after cycling faces. The name and
model also appeared in character selection, and a dedicated female QA character
entered the prologue with a matching body and portrait. This repair is local
client compatibility and requires no additional server packet or gameplay rule.
The same character then reconnected through a fresh original-client process;
its appearance, inventory, scene, position and prologue state were unchanged.
