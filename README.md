<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="art/octane-logo.svg">
    <img src="art/octane-logo-on-light.svg" alt="Octane" width="60%">
  </picture>
</p>

# Octane

A story-mode menu for **GTA VI**, based on **[Kerosene](https://github.com/ACDevkit/Kerosene)** by ACDevkit (MIT). Offline
only. Made for **game version 1.0.2.1** (Xbox Series).

Octane is a separate, unofficial project: it isn't made or supported by the Kerosene team. Please report problems with
Octane here, not to them.

## What Octane changes

- **Player > Unlocks:** the vehicle parts, weapons and clothes the game keeps behind challenges, races and the story, open in
  the shops. The paid editions' items are left alone.
- **Remember My Options**, rewritten: the cheats you switch on come back as soon as the game starts.
- **Wear Their Look** no longer freezes the game twice a second.
- **Add BuckMe** pays in through the game's own transaction, so the money can be spent (realKarasu's pull request
  [#98](https://github.com/ACDevkit/Kerosene/pull/98)). Lock and Set BuckMe stay off.
- **jaxe** is recognised, with keys of its own: F12 opens the menu.
- Its own name, logo, colours and update check.

Everything is in the [changelog](CHANGELOG.md).

## Install

**[Download the latest release](https://github.com/Nihtmaere/Octane/releases/latest)**, close the game and follow `INSTALL.txt`
in the zip ([also here](release/OCTANE-INSTALL.txt)):

- **jaxe:** `Kerosene.asi` goes in `kerosene-patched`, the `Kerosene` folder in `kerosene\mods`. jaxe overwrites what you
  put straight into `mods`.
- **Other emulators:** install [Kerosene 0.11.0](https://github.com/ACDevkit/Kerosene/releases/tag/v0.11.0-alpha) first
  (Octane runs on its `ViceHook.dll`), then copy both into the same `mods` folder.

The files keep Kerosene's names on purpose: launchers, addons and your saved settings look for them. Octane replaces
Kerosene, so keep only one of the two. Don't use Kerosene's updaters: they would put Kerosene back.

## Features

- **Player:** **Unlocks** (parts, weapons and clothes kept behind challenges), God Mode, health regeneration, armour, No Ragdoll, Run Speed up to 5x, Super Jump, Unlimited Focus,
  invisibility, wanted level (6 stars, lock), Heat, Criminal Profile and Relationship, Noclip, First Person, cash and
  BuckMe (with locks)
- **Model Changer:** become any of 2,535 peds (310 animals, with controls to attack, jump, call and fly), Wear Their
  Look, Play as / Copy Nearest NPC, Saved NPCs, Saved Character Looks
- **Wardrobe:** the game's whole 6,311-piece catalog for Jason, Lucia and any ped, outfits 1:1, Character Looks, Take
  Off Everything, Body Shape (EXP)
- **Weapons:** every weapon by name, infinite ammo, explosive / incendiary rounds, one-hit kills, Loadouts
- **Vehicles:** all 327 models plus 20 police and service versions, repair and performance, custom paint, nitrous,
  Police Siren, Auto Drive, Grip, Vehicle Jump, fuel and keys, no trackers
- **Spawner:** vehicles, peds and bodyguards that follow you and fight for you
- **Street Races:** record a route by driving it, then race the clock: checkpoints, laps, splits, best times per vehicle
- **Teleport:** waypoint, undo, saved spots, 1,414 named places, coordinates; always lands on the ground
- **World:** time and every weather type, Clear Area, Reveal Map, traffic and ped density, riots, gravity
- **Director tools:** freecam, Ghost Observer, Clean Recording Mode, slow motion, speedometer, ESP and minimap blips,
  1,424 animations, NPC Inspector
- **Menu:** Favorites (your most used rows on one page), Remember My Options, Key Bindings, hotkeys on keyboard or pad, 8 languages, custom themes, addons

Every feature, with its status, is in [docs/FEATURES.md](docs/FEATURES.md).

**Badges:** no badge = checked in the game; **EXP** = built on natives not yet confirmed in game (Settings >
Experimental Options locks them); **N/A** = the game has no known way to do it yet (the row names the alternative).
*Settings > Advanced > Diagnostics* checks the natives live.

## Languages

English (default), 简体中文 (by [xuanwoa](https://github.com/xuanwoa)), Français, Deutsch, Español (Latinoamérica),
Português (Brasil), Русский and Türkçe: **Settings > Language**, then reload the plugins (saved as `language=fr-FR` and
so on in `Kerosene\settings.ini`). Clothing, vehicle and weapon names are the game's own in each of its languages;
anything not translated yet shows in English. To translate: [docs/TRANSLATING.md](docs/TRANSLATING.md).

## Controls

| | Keyboard | Pad (Xbox / PlayStation) |
|---|---|---|
| Open / close | F12 under jaxe; F7 / F6 / F4 / F5 elsewhere* | RB + d-pad left (R1 + left)* |
| Move / change value | Arrows (or Num 8 2 4 6) | d-pad |
| Select / Back | Enter (Num 5) / Backspace or - (Num 0) | A / B (cross / circle) |
| Ghost Observer / Noclip / First Person / Clean recording | F9 / F11 / F5 / F8 under VIctory* | two buttons you pick* |
| Any row of the menu (Key Bindings) | a key or combination you pick | two buttons you pick |
| Noclip, freecam | WASD, Space/E up, Ctrl/Q down, Shift fast, Alt slow | sticks, triggers |

\* Change them in **Settings > Hotkeys** (press a row, then the key, or hold one pad button and press another; Esc
gives it no key). The automatic keys avoid each emulator's own; the full list is in
[release/INSTALL.txt](release/INSTALL.txt). Xbox, PlayStation and Switch Pro pads work over USB or Bluetooth with nothing
to install, and WASD still drives while the menu is open.

## Addons

Other plugins can add pages under **Addons**: drop the addon's `.asi` next to `Kerosene.asi`. Each can be switched off
in Settings > Advanced > Addon Settings, and one that keeps crashing is switched off for you. Only install addons you
trust. Making one takes a single C header and two functions: [docs/ADDONS.md](docs/ADDONS.md) and the examples in
`examples\` (addon API by [NaVAWU](https://github.com/NaVAWU), [pull request #30](https://github.com/ACDevkit/Kerosene/pull/30)).

## Known limits

Liveries and part upgrades, playing a single animation clip and skipping a mission have no known way in the game yet. While
you play as another model the story can't find Jason or Lucia (use Wear Their Look instead). Cash works on
game version 1.0.2.1 only. The full list, with reasons: [docs/KNOWN-LIMITS.md](docs/KNOWN-LIMITS.md).

## Building from source

Install Visual Studio 2022+ (or the Build Tools) with **Desktop development with C++** and double-click `build.bat`: it
writes `build\Kerosene.asi`. Details, the code layout and the research notes: [docs/DEVELOPING.md](docs/DEVELOPING.md).
The pages in `docs\` and `release\` come from Kerosene and still use its name.

## Credits

Octane is **[Kerosene](https://github.com/ACDevkit/Kerosene) by [ACDevkit](https://github.com/ACDevkit)** with changes
of its own. Nearly everything in it was made by ACDevkit and the people below, for Kerosene.

- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): the script hook Octane runs on (the zip's build is the
  [`larp-support`](https://github.com/ACDevkit/vicehook/tree/larp-support) branch). ScriptHook VI's GTA VI NativeDB
  (CC BY 4.0): native names. ViceViewerVI / OpenVI-CE name list (MIT): model names. vicerpf: the data scripts' archive
  tool. [GTA VI Landmarks Data](https://map.gtadb.org) (CC BY 4.0) by gtadb.org and contributors: the positions in
  `locations.txt` (reformatted, regions and categories added).
- Code and pull requests: [xuanwoa](https://github.com/xuanwoa) (#15, the translation system and Chinese),
  [wangziyi12939](https://github.com/wangziyi12939) (#15, CJK wrapping), [NaVAWU](https://github.com/NaVAWU) (#30, addons),
  [woxa99](https://github.com/woxa99) (#20, Vodka, Play as Nearest NPC, Saved Character Looks, Add Cash from $0),
  [Gamen0ut](https://github.com/Gamen0ut) (#54-#59, #62, #67, #70-#72, #109: fuel and keys, Criminal Profile, Focus,
  Relationship, Wanted Level, locks, Remember Options, Heat, Super Jump, Police Siren, Grip, Vehicle Jump, Key Bindings),
  [SixEyedVixen](https://github.com/SixEyedVixen) (#68, health regeneration and armour),
  [akarakalp](https://github.com/akarakalp) (#94, #92, #51: Auto Drive, hotkeys, Turkish), [urattems](https://github.com/urattems)
  (#80, French), Guilherme (#73, Brazilian Portuguese), [lixiangwuxian](https://github.com/lixiangwuxian) (#35,
  Criminal Profile), [Kyuhl](https://github.com/Kyuhl) (#48, Reveal Map), [Marek-Codex](https://github.com/Marek-Codex)
  (#49, #23: larp keys, Vehicle Mods), [lemonteaau](https://github.com/lemonteaau) (#16, No Ragdoll),
  [dschmidt10](https://github.com/dschmidt10) (#26, Character Looks), [nvianin](https://github.com/nvianin) (#1, wardrobe
  for any ped), [arcalone](https://github.com/arcalone) (#13, Take Off Everything).
- Reports and ideas: [BrianFinch-1](https://github.com/BrianFinch-1) (#75), [Shametal](https://github.com/Shametal) (#25),
  [IAmZT90](https://github.com/IAmZT90) (#76), [xiaomingwa](https://github.com/xiaomingwa) (#89),
  [kleokaye-del](https://github.com/kleokaye-del) (#40), [0x4D6174](https://github.com/0x4D6174) and
  [joe85](https://github.com/joe85) (#41), [gtxyy](https://github.com/gtxyy) (#77, #78), TreehunterAPP (Discord), a
  Fluxer community user (the Reload Plugins key).
- Research (no code taken unless noted): [Modmee Character Editor](https://github.com/Modmee/modmee-character-editor)
  (GPL-3.0-or-later, used with permission; KLVS and Z-ROX's research) for Body Shape; SixNG by holdmysocks (body-control
  names); the [Protagonist Swap Mod](https://github.com/Sweet-Victory/protagonist-swap-mod) by Sweet-Victory; VISE by
  letilav0 and [KillianG/gta6-mod-sdk](https://github.com/KillianG/gta6-mod-sdk) (MIT); [VIper](https://github.com/viper-community/viper);
  [DurtyFree's GTA VI data dumps](https://github.com/DurtyFree/gta-vi-data-dumps); worldsmith by worldsmithh;
  [first-person-native](https://github.com/ChuangHoward902/first-person-native) (MIT); [openrage](https://github.com/ragetools/openrage)
  (MIT); [oakboat/gta6master](https://github.com/oakboat/gta6master) (MIT); and the emulators' own sources (LarpCity,
  larp-amd, MiniXS, Vodka, larp-dilih, foxhound, kilo-nvidia, darner, Ocean Drive).

Each finding was checked against the game exe, and Kerosene's code is its own; `release\THIRD-PARTY.txt` has the
details and licences. Not affiliated with Rockstar Games or Take-Two. Story mode only; Octane never touches online
play. This repository contains no game files: the scripts in `tools/` read your own copy.

## Licence

MIT (`LICENSE`), as Kerosene: copyright (c) 2026 ACDevkit and the Kerosene contributors. The original is at
[github.com/ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene) and [kerosene.gg](https://kerosene.gg). If you share
or change Octane, keep the notice in `LICENSE` and the third-party credits above and in `release\THIRD-PARTY.txt`, which carry
their own terms (the NativeDB and the landmarks data need attribution under CC BY 4.0).
