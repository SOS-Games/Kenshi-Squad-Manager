# Kenshi Squad Manager

Phase 1 of a RE_Kenshi plugin that automates the squad you currently have selected. It does not touch your other squads, and it does not use hotkeys. Two modules run on a timer:

- **Combat.** When anyone in the current squad is attacking or being attacked, the other members who can still fight are ordered onto the nearest hostile. Members who are taking hits without fighting back (passive, or idle with no target) are forced to engage. Passive is turned back on after the fight for people this plugin cleared.
- **Healing.** After the fight has been quiet for a few seconds, squadmates treat the worst injuries first: bleeding, then the people closest to going down. If the medic has no first aid kit, a spare is taken from whoever in the squad has the most, including pack animals. The donor keeps one kit when they can. Skeleton and robotic-limb injuries use a robotics repair kit when that sharing is enabled.

Carrying downed people to beds is intentionally not in this version.

The plugin is GPL-3.0 because KenshiLib is GPL-3.0. See `LICENSE`.

## Install

Build `Kenshi-Squad-Manager.dll`, then copy this folder into your Kenshi mods directory:

```text
Kenshi\mods\Kenshi-Squad-Manager\
    Kenshi-Squad-Manager.dll
    Kenshi-Squad-Manager.mod
    RE_Kenshi.json
    mod-config.json
```

`RE_Kenshi.json` lists the plugin. The `.mod` file is the stub Kenshi uses to show the mod. Enable **Kenshi-Squad-Manager** in the launcher, with RE_Kenshi 0.3.x already installed (the build this plugin is written against ships KenshiLib 0.5.0).

Start Kenshi and look at `RE_Kenshi_log.txt`. A working load looks like:

```text
Kenshi-Squad-Manager INFO: Kenshi Squad Manager 0.1.0 loading.
Kenshi-Squad-Manager INFO: Settings loaded. enabled=1 tick=750ms combat=1 healing=1 debug=0.
Kenshi-Squad-Manager INFO: Watching the selected squad. Combat and healing run on a timer. No hotkeys.
Kenshi-Squad-Manager INFO: Watching the current squad (N members).
```

Supported game versions are Kenshi 1.0.65 and 1.0.68, Steam and GOG. Any other version logs an error and the plugin stays inactive.

Edits to `mod-config.json` are picked up on the next tick. You do not need to restart unless the file was missing when the plugin loaded and you want a clean log. Set `debug_logging` to `true` while testing. That adds one line per attack order, passive change, kit move, and heal order. Leave it off in normal play.

## Build

You need CMake 3.20 or newer, the x64 MSVC toolset, the [KenshiLib v0.5.0](https://github.com/BFrizzleFoShizzle/KenshiLib/releases/tag/v0.5.0) headers and import library, and [Boost 1.60.0](https://archives.boost.io/release/1.60.0/source/boost_1_60_0.zip) headers.

The release zip contains `KenshiLib.lib`. It does not contain headers. Clone the matching tag for the headers and for the Ogre and MyGUI import libraries under `Libraries\`:

```bat
git clone --depth 1 --branch v0.5.0 https://github.com/BFrizzleFoShizzle/KenshiLib.git
```

The DLL that runs inside Kenshi should be built with the Visual Studio 2010 x64 toolset (`-T v100`, also called `Windows7.1SDK`). Kenshi itself was built with that compiler. `std::string` is a different size in later MSVC, and `GetKenshiVersion()` returns one. A DLL built with a newer toolset can still compile and link, which is what CI checks, but it is not safe to put in the game.

Build the copy you install with `--config Release`. Release compiles with `/GL` and links with `/LTCG` (whole program optimization). KenshiLib's `GetRealAddress` only accepts the stub that lives in `KenshiLib.dll`. Without those flags, MSVC leaves a jump thunk in `Kenshi-Squad-Manager.dll` and the game stops at startup with `Incorrect address in KenshiLib::GetRealAddress()`.

KenshiLib 0.5.0 headers use the `override` keyword. The VS2010 compiler does not. This project forces `src/msvc_compat.h` on that toolset so those headers still parse. The include path also lists `Include\kenshi` and `Include\ogre`, which the VS 2010 preprocessor needs to resolve headers such as `kenshi/combat/CombatClass.h`. If a v100 build then fails inside a KenshiLib header for some other C++11 syntax, that is a header limitation. CI compiles with the runner's MSVC instead, against the same v0.5.0 headers, import library, and Boost 1.60 headers.

```bat
cmake -S . -B build -A x64 -T v100 ^
  -DKENSHILIB_INCLUDE=C:\deps\KenshiLib\Include ^
  -DKENSHILIB_LIBRARY=C:\deps\KenshiLib\KenshiLib.lib ^
  -DBOOST_INCLUDE=C:\deps\boost_1_60_0
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Drop `-T v100` only for a compile check. The ready-to-copy folder is:

```text
build\Release\Kenshi-Squad-Manager\
```

`KENSHILIB_ROOT` can be used instead of the two KenshiLib paths when that directory contains both `Include\` and `KenshiLib.lib`. CMake links Ogre and MyGUI from the parent of the Include directory. It looks in `Libraries\ogre\` and `Libraries\mygui\` (KenshiLib git checkout) and also directly in `Libraries\` (`OgreMain_x64.lib` and `MyGUIEngine_x64.lib`, the KenshiLib_Examples_deps layout). Those import libraries are not in the KenshiLib release zip.

## Settings

`mod-config.json` sits next to the DLL. Unknown keys are ignored, so a future module can add its own section. A wrong type, such as `"enabled": 1`, is rejected and the previous settings stay in effect.

| Key | Default | What it does |
| --- | --- | --- |
| `enabled` | true | Master switch. The hook stays installed, so turning it back on does not need a restart. |
| `debug_logging` | false | Extra lines in `RE_Kenshi_log.txt`. |
| `tick_interval_ms` | 750 | How often the modules look at the squad. Clamped to 100–5000. |
| `combat.enabled` | true | Squad attack orders. |
| `combat.skip_downed` | true | Do not order KO, crippled-prone, or downed members. |
| `combat.skip_unconscious` | true | Do not order unconscious members. |
| `combat.skip_incapacitated` | true | Do not order crippled humanoids, or humanoids with no arm to fight with. Animals are exempt. |
| `combat.skip_carriers` | true | Do not make someone drop an ally they are carrying. Cargo that is not a person is fine. |
| `combat.skip_near_death` | true | Skip members who are probably dying, or whose blood is under the fraction below. |
| `combat.near_death_health_fraction` | 0.2 | Blood divided by max blood. |
| `combat.include_animals` | true | Animals in the squad can be sent into the fight. |
| `combat.restore_passive_after_combat` | true | Turn passive back on after the fight, only for members this plugin cleared. |
| `combat.order_reissue_ms` | 2500 | Wait this long before repeating an attack order that did not stick. |
| `healing.enabled` | true | Post-combat healing. |
| `healing.post_combat_cooldown_ms` | 4000 | Quiet time required before the first heal order. |
| `healing.hostile_clear_radius_m` | 45 | A hostile who has not swung still blocks healing inside this distance. `0` means any known hostile blocks healing. An active fight blocks healing at any distance. |
| `healing.keep_kits_on_donor` | 1 | Never take a donor's last kit when this is 1. `0` allows giving away the last kit. |
| `healing.share_robot_kits` | true | Use robotics kits for skeletons and for robotic injuries that are not active bleeding. |
| `healing.min_aid_score` | 0.01 | Kenshi's own first-aid score required before a quiet injury is treated. Bleeding and "probably dying" skip this gate. |
| `healing.max_orders_per_tick` | 3 | How many new heal orders one tick may issue. |
| `healing.order_reissue_ms` | 3000 | Wait this long before ordering the same patient again. |

## How it decides

The current squad is `PlayerInterface::getCurrentActivePlatoon()` and that container's `getThings()` list, filtered to characters. It is not every character you own.

Someone counts as in the fight when they are in combat, have an enemy attack target, are under a melee swing, or have anyone in their attacker list. Hostiles are those attack targets, the attacker list, and enemy entries on the threat list. Idle members are sent to the nearest of those, with no distance cap. A member who is already attacking one of them is left alone so the order does not restart their swing. Downed members are not ordered, but their attackers are still targets for everyone else.

Healing waits until that fight flag is clear and no known hostile is inside the radius. Patients can be down or unconscious. Dead members are skipped. Bleeding is treated before "probably dying", then higher first-aid score, then lower blood. Humans who are bleeding get a first aid kit even if their robotic score is worse. Skeletons get a robotics kit and are skipped when robot kits are disabled. Animals can donate kits. They are not used as medics. One medic is assigned to one patient. Nobody is ordered to carry a body to a bed.

## What is read from offsets

KenshiLib method calls are used wherever a method exists. A few plain fields are read at the byte offsets printed in the KenshiLib 0.5.0 headers, because those offsets belong to the game object and do not depend on this compiler's `std::string` layout:

| Field | Offset | Header |
| --- | --- | --- |
| `CombatClass::attackersH` | 0x1F8 | `kenshi/combat/CombatClass.h` |
| `CombatClass::threats` | 0x220 | same |
| `MedicalSystem::blood` | 0x70 | `kenshi/MedicalSystem.h` |
| `InventorySection::width` / `height` | 0x30 / 0x34 | `kenshi/Inventory.h` |
| `chargesLeft`, `itemFunction`, `isEquipped`, `quantity` | 0x118, 0x124, 0x129, 0x12C | `kenshi/Item.h` |
| `RaceData::robot` | 0x7C | `kenshi/RaceData.h` |
| `Character::isCarryingSomething` | 0x348 | `kenshi/Character.h` |

Lists already stored on the game (`getThings`, inventory sections, attackers, threats) are read in place. The plugin does not build its own `lektor` for the game to fill. That avoids leaking the buffer every tick and avoids calling a virtual destructor on a list this compiler laid out. `getCharactersWithinSphere` is not used. Its radius arguments are not documented, and the squad's own attacker and threat lists are the hostiles the fight is actually about.

`getOverallHealthRating()` is only stored as a tie-break. Its scale is not documented, so it is not used as a threshold. Near-death uses blood / `getMaxBlood()` and `isProbablyDying()`.

Kit counts are item stacks with charges left, not the charge counter. An empty kit is ignored. An equipped kit counts as "this person has one" and is not taken out of their hands.

## Try it in game

CI compiles the DLL and runs the config tests. It cannot start Kenshi. Check these by hand:

1. Load a save, select one squad, and confirm the log reports that squad's size. Select a different squad and, with debug logging on, confirm the size line follows the new selection. The squad you left should not receive orders.
2. Pull one member into a fight with the others on a job or far away. The others should drop the job and run in, including a member who is across the map.
3. Set one member to Passive and let an enemy hit them. They should fight back. After the enemies are dead or gone, Passive should come back. A member who was already Passive and was not cleared by the plugin should stay Passive.
4. Put a medic on Passive while they are carrying a downed friend. They should not drop that friend to join the fight.
5. With the guards left on, a downed, unconscious, or nearly dead member should not be ordered to attack. Everyone else should still help them.
6. After the fight, wait out the cooldown. The worst bleeder should be treated first. Take every first aid kit off the medic and leave extras on a pack animal. One spare should move to the medic, and the animal should keep a kit. A skeleton with a damaged limb should get a robotics kit, not a first aid kit, when robot sharing is on.
7. Pause the game, or load a save, and confirm no new orders are logged until you are playing again.
8. Set `"enabled": false`, save, and confirm orders stop without a restart. Set it back to true and confirm they resume.

## Adding a module later

Feeding and looting are not implemented. A new module is a class with `id()`, `onConfigLoaded()`, and `tick()`, registered next to combat and healing in `src/plugin.cpp`. `tick()` receives the snapshot of the current squad only. Add a section to `mod-config.json` and a settings struct in `src/config.h`. The loader already ignores unknown keys and only reads keys it knows, so a new section does not disturb combat or healing.

## License

GPL-3.0. KenshiLib headers and `KenshiLib.lib` stay where you installed them. They are not vendored in this repository.
