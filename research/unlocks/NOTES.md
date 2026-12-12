# Unlocks (Kerosene-VN, 2026-12-12): static analysis of game build 1.0.2.1, nothing checked in game yet

Read with Windows' own dbgeng.dll from the executable on disk (nothing was run).

- `UNLOCK_IS_UNLOCKED` 0x49FBF18A3B499F38 -> handler 0x044CB870 -> 0x01500390(item): the item is in the table
  (0x015003E0) and its flag byte has bit 2 (0x0093E920(table, item, mask)). VISIBLE asks for bit 4, _UNLOCK_IS_NEW for 1
  (0x044D2560), _UNLOCK_IS_LOOTABLE for 0x10 (0x044D25B0). The game's own code calls 0x0093E920 directly too.
- Table: pointer at 0x0A922F90. +0 u32 capacity (power of two), +4 u32 count, +8 entries of 16 bytes {u32 item, u32, u8* flags},
  +28 lock, +48 state bits (1: loading, quiet), +70 a second map with the "new" markers.
- 0x0093EA00(table, item, flags) sets the byte (bit 1 kept) and tells the listeners. Only caller: ApplyUnlock
  0x0093E830(table, {u32 item, u8 flags, u32}*, u32 reason).
- ApplyUnlock's callers: 0x02EBA930 and 0x02ECE1F0 (an inventory transaction carries unlocks: an award just given), and
  0x0287AD40 / 0x0287AFA0 (a save loading): the table is emptied (0x02B25EF0), then for every award of the award list the
  number the player holds (0x00B1EF00, inventory 0xC0000002) is replayed, reason 0x781E7A31. So unlocks aren't saved:
  they follow from the awards held.
- Not done: giving the award itself (that would complete the challenge for good). The award items and which challenge
  gives which aren't mapped.

## In game, 2026-12-12 (first version)

- Table 28,028 items: 0 of the mod catalog's 52,783 part hashes are in it, 6,205 clothes, 114 weapon names, 21,709 others.
  56 weapons went from locked to unlocked + visible, and the gun store still showed the lock ("Get gold in all ranges").
- Flag names, from 0x00609C10: UF_NEW 1, UF_UNLOCKED 2, UF_VISIBLE 4, UF_PURCHASABLE 8 (0x74E82225), UF_LOOTABLE 0x10. The native
  0xA690DB2A8556E584 (0x044CB810 -> 0x020F4290) asks for 8, and the first version never set it.
- The table's items are catalog ids. Catalog in memory: pointer at 0x0ABB75A0, +58 entries of 0x68 bytes (id +10, class +18),
  +60 u16 count (as 0x00A0F160 and 0x01DF7560 walk it). Classes: vehiclemod 7A5E4819, weapon E68A4A98, weapon_mod C38FD3EF.
- 0x02AD1940 (the engine's own "is it unlocked") says yes for an item that isn't in the table.

## Paid editions (static, 2026-12-12)

- Award catalog: pointer at 0x0ABB81F8, +18 rows of 0x70 bytes sorted by id, +20 u16 count. Row: +0 u32 id, +30 list, +38 u16
  count. List entry, 0x18 bytes: +0 u32 item, +8 flag records of 0xC bytes {u32 name, u8 on, u32 condition}, +10 u16 count.
  Found by 0x00312600, walked by 0x02EBF6E0 -> 0x00609A20.
- tools/re/wardrobe_audit/flags.json: award 370622CB locks 304 wardrobe pieces and 001414A1 unlocks 302 of them: the stock
  of Stock 305, Electric Fang Tattoo and Sara's Unisex Salon (Ultimate Edition only). 90EE1CD2 / 612037F0 + EF8FEB56: 12 pieces
  in an 80s style, taken for the pre-order pack. Unlocks skips all items of the four awards, vehicle parts included.

To check in game: the counts line `unlocks: table ...` in ViceHook.log; a locked underglow and wheel set in a mod shop, and
a locked gun in a gun store, with the switch off, then on; bought things after the switch is off and after a reload.
