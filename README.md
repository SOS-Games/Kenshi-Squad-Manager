# Kenshi Squad Manager

A RE_Kenshi plugin that automates the squad you currently have selected. It does not touch your other squads, and it does not use hotkeys. Six modules run on a timer when they are enabled in `mod-config.json`:

- **Combat.** When anyone in the current squad is attacking or being attacked, the other members who can still fight are ordered onto the nearest hostile. Members who are taking hits without fighting back (passive, or idle with no target) are forced to engage. Passive is turned back on after the fight for people this plugin cleared.
- **Healing.** After the fight has been quiet for a few seconds, squadmates treat the worst injuries first: bleeding, then the people closest to going down. If the medic has no first aid kit, a spare is taken from whoever in the squad has the most, including pack animals. The donor keeps one kit when they can. Skeleton and robotic-limb injuries use a robotics repair kit when that sharing is enabled.
- **Feeding.** Cooked food is moved into the inventory of squad members who eat, before hunger falls to the raw-meat line. Food comes from other members of this squad and from pack animals in this squad, including an equipped backpack. The hungriest member is fed first. A human donor keeps `human_donor_reserve` cooked meals and can still give the rest while they themselves are hungry. A donor who is hungrier than the recipient is left alone. Skeletons and other races that do not eat are skipped. Raw meat is not treated as cooked food.
- **Looting and gear.** The squad picks up whitelisted items and useful gear from downed, unconscious, or dead enemies, and from loose items nearby, including while a fight is still going. Standing fighters are left alone. A weapon is replaced only by the same weapon type at a higher grade. Empty hands stay empty. Armour is chosen by coverage and cut, blunt, and harpoon resistance, and a piece whose cut and blunt average is under the armour floor is left alone whatever its grade. The move is undone unless that piece is actually worn afterwards, and the piece it replaced goes back to the pack or the body, including when it is below the stockpile grade. Spare gear at or above the chosen grade, and above the armour floor, can be moved onto pack animals, including into an equipped backpack. Whitelist items are still picked up.
- **Outpost unloading.** When the selected squad is inside one of your outposts, raw meat, crafting ingredients, and unequipped weapons and armour move into your storage in that outpost. Cooked food stays on the squad. Anyone with an assigned job, or who is hauling or crafting, is left alone, including the raw meat a cook is carrying to a campfire. Pack animals and members with no job are unloaded. A matching box, such as a meat barrel, is used whenever one accepts the item. A full matching box is not a reason to use the camp chest. Food uses general storage only when no matching box exists and the fallback is turned on. Gear uses general storage when no weapon or armour box accepts it. Equipped gear and medkits, splints, and robotics kits stay. Unfinished buildings are skipped. Houses you own in an NPC town are left alone.
- **Campfire collection.** Every pass, finished cooked food is taken from the output of your campfires and stoves and put on the squad member with the least food, up to the cooked-food target. Anything left in the output, and a full output in particular, goes to a pack animal or the cook so the slot is cleared and the cook does not stand idle. Raw input and anything still cooking stay on the fire. The plugin does not cook. After a full output is cleared, the assigned cook is asked to pick the job back up only if they have not already gone back to work.

Carrying downed people to beds is intentionally not in this version.

If [Mod Config Menu](https://github.com/xxxLEOPARDxxx/LEOPARD-Kenshi-Plugins) is installed, the same settings appear under Options → MCM. The plugin does not require it. Without MCM, edit `mod-config.json`. The menu header is vendored from xxxLEOPARDxxx (`shared/ModConfigMenu.h`).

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
Kenshi-Squad-Manager INFO: Kenshi Squad Manager 0.2.9 loading.
Kenshi-Squad-Manager INFO: Always-Loot: loaded N saved items from <path to always-loot.json>.
Kenshi-Squad-Manager INFO: Settings loaded. enabled=1 tick=750ms combat=1 healing=1 feeding=1 looting=1 unload=1 cooking=1 debug=1.
Kenshi-Squad-Manager INFO: Watching the selected squad. Combat, healing, feeding, looting, outpost unloading, and campfire collection run on a timer. No hotkeys.
Kenshi-Squad-Manager INFO: Watching the current squad (N members).
```

Supported game versions are Kenshi 1.0.65 and 1.0.68, Steam and GOG. Any other version logs an error and the plugin stays inactive.

Edits to `mod-config.json` are picked up on the next tick. Changes made in Mod Config Menu are written back to that file immediately. You do not need to restart unless the file was missing when the plugin loaded and you want a clean log. Debug logging is on by default. It adds one line per attack order, passive change, kit move, heal order, food move, loot, and unload. Turn `debug_logging` off in Mod Config Menu when you want a quiet log. A 0.2.2 file that still has debug off only because that was the old default is turned on once and saved. A file that already has `settings_version` keeps the debug choice you saved.

## Build

You need CMake 3.20 or newer, the x64 MSVC toolset, the KenshiLib headers from [KenshiLib_Examples_deps](https://github.com/BFrizzleFoShizzle/KenshiLib_Examples_deps) (`KenshiLib\Include`), the import libraries in that repo's `KenshiLib\Libraries` (Git LFS), and [Boost 1.60.0](https://archives.boost.io/release/1.60.0/source/boost_1_60_0.zip) headers.

Use that include tree, not the KenshiLib v0.5.0 git tag. The tag defines `taskPriority` only in `Enums.h`. The examples-deps headers define the same enum in both `Tasker.h` and `AI\AITaskSystem.h`. A file that includes both compiles against the tag and fails against the examples-deps headers (`error C2011: 'taskPriority' : 'enum' type redefinition`). CI clones the examples-deps repo so it sees the same headers a local deps checkout uses.

The DLL that runs inside Kenshi should be built with the Visual Studio 2010 x64 toolset (`-T v100`, also called `Windows7.1SDK`). Kenshi itself was built with that compiler. `std::string` is a different size in later MSVC, and `GetKenshiVersion()` returns one. A DLL built with a newer toolset can still compile and link, which is what CI checks, but it is not safe to put in the game. GitHub-hosted runners do not install the VS2010 v100 toolset, so CI cannot pass `-T v100`. It still compiles with the runner's MSVC, against the examples-deps headers.

Build the copy you install with `--config Release`. Release compiles with `/GL` and links with `/LTCG` (whole program optimization). KenshiLib's `GetRealAddress` only accepts the stub that lives in `KenshiLib.dll`. Without those flags, MSVC leaves a jump thunk in `Kenshi-Squad-Manager.dll` and the game stops at startup with `Incorrect address in KenshiLib::GetRealAddress()`.

KenshiLib headers use the `override` keyword. The VS2010 compiler does not. This project forces `src/msvc_compat.h` on that toolset so those headers still parse. The include path also lists `Include\kenshi` and `Include\ogre`, which the VS 2010 preprocessor needs to resolve headers such as `kenshi/combat/CombatClass.h`. If a v100 build then fails inside a KenshiLib header for some other C++11 syntax, that is a header limitation.

```bat
cmake -S . -B build -A x64 -T v100 ^
  -DKENSHILIB_INCLUDE=C:\deps\KenshiLib_Examples_deps\KenshiLib\Include ^
  -DKENSHILIB_LIBRARY=C:\deps\KenshiLib_Examples_deps\KenshiLib\Libraries\KenshiLib.lib ^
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

`mod-config.json` sits next to the DLL. Unknown keys are ignored on load. A wrong type, such as `"enabled": 1`, is rejected and the previous settings stay in effect. Saving from Mod Config Menu rewrites the file from the known settings, so keep new keys in `SaveConfigFile` as well.

| Key | Default | What it does |
| --- | --- | --- |
| `enabled` | true | Master switch. The hook stays installed, so turning it back on does not need a restart. |
| `debug_logging` | true | Extra lines in `RE_Kenshi_log.txt`. |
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
| `feeding.enabled` | true | Restock cooked food for members who eat. |
| `feeding.hunger_threshold` | 220 | Restock when hunger has fallen below this. The bar runs from 300 (full) toward 0. Raw meat is eaten near 200, and the starving label is near 100. Clamped to 0–300. |
| `feeding.target_food_count` | 2 | Cooked food to leave on each eater. Clamped to 1–30. |
| `feeding.pull_from_squad` | true | Take cooked food from other humanoids and from animals that are not pack animals. |
| `feeding.pull_from_pack_animals` | true | Take cooked food from pack animals in this squad. |
| `feeding.human_donor_reserve` | 1 | Cooked food a human donor keeps, including when that donor is already hungry. The hungriest member is fed first, and a donor who is hungrier than the recipient is skipped. Pack animals keep none unless they are that hungry, in which case they keep `target_food_count`. |
| `feeding.check_interval_ms` | 2000 | Time between feeding passes. Clamped to 100–60000. |
| `looting.enabled` | true | Loot, equip, and stockpile. Downed, unconscious, and dead bodies are still searched while the squad is in combat. |
| `looting.always_loot` | true | Pick up items whose GameData string id is in `always_loot_ids`. |
| `looting.auto_equip_weapons` | true | Equip a weapon only when it is the same category as one the character already has equipped, and a strictly higher grade. Unarmed characters are left unarmed. |
| `looting.auto_equip_armor` | true | Equip the highest coverage-and-resistance piece that fits the slot and the race. Stealth penalties are ignored. An empty armour slot can be filled. |
| `looting.stockpile_to_pack_animals` | true | Move unequipped weapons and armour onto a pack animal in this squad when there is room. |
| `looting.stockpile_always_loot` | true | Also move always-loot items onto those pack animals. |
| `looting.min_stockpile_grade` | 2 | Lowest gear grade to stockpile, from `Gear::level_0_100`. 0 Prototype (0–15), 1 Shoddy (16–35), 2 Standard (36–50), 3 High (51–65), 4 Specialist (66–80), 5 Masterwork (81 and up). A chosen grade also keeps every grade above it. Weapons and armour use the same bands. Armour also has to clear `min_armor_resistance`. |
| `looting.min_armor_resistance` | 10 | Average of the item's cut and blunt resistance. Kenshi stores these as the same numbers the armour tooltip shows as percents. Armour below this is never stockpiled and never auto-equipped, at any grade. 10 is below a bandana (about 0 blunt and 4 cut), a rag shirt (about 4 and 8), and a cloth shirt (about 6 and 12), and above leather and metal armour. `0` keeps every piece. Items on the always-loot list are still picked up. |
| `unload.enabled` | true | While the selected squad is inside one of your outposts, move items into your storage there. An owned house in an NPC town is not an outpost. |
| `unload.food` | true | Raw meat and crafting ingredients from pack animals and members with no job. Cooked food stays on the squad. |
| `unload.gear` | true | Unequipped weapons and armour, including pieces under the armour floor. |
| `looting.loot_radius_m` | 30 | Distance from a squad member. Clamped to 1–250. A few members are scanned each pass so a spread-out squad is still covered. |
| `looting.check_interval_ms` | 1500 | Time between looting passes. Clamped to 100–60000. |
| `looting.always_loot_ids` | `[]` | GameData `stringID` values, such as the id of an animal tooth or a hide from any loaded mod. The id is what is stored. The menu shows the in-game item title. An id whose mod is later removed stays in the file and is counted as not loaded. It is not shown as a title. |
| `cooking.enabled` | true | Take finished cooked food from player campfires and stoves at your outpost and put it on the squad. |
| `cooking.target_food_count` | 5 | Cooked food to keep on each member who eats. A full campfire still empties after that, onto a pack animal or the cook. Clamped to 1–30. |

## How it decides

The current squad is `PlayerInterface::getCurrentActivePlatoon()` and that container's `getThings()` list, filtered to characters. It is not every character you own.

Someone counts as in the fight when they are in combat, have an enemy attack target, are under a melee swing, or have anyone in their attacker list. Hostiles are those attack targets, the attacker list, and enemy entries on the threat list. Idle members are sent to the nearest of those, with no distance cap. A member who is already attacking one of them is left alone so the order does not restart their swing. Downed members are not ordered, but their attackers are still targets for everyone else.

Healing waits until that fight flag is clear and no known hostile is inside the radius. Patients can be down or unconscious. Dead members are skipped. Bleeding is treated before "probably dying", then higher first-aid score, then lower blood. Humans who are bleeding get a first aid kit even if their robotic score is worse. Skeletons get a robotics kit and are skipped when robot kits are disabled. Animals can donate kits. They are not used as medics. One medic is assigned to one patient. Nobody is ordered to carry a body to a bed.

Feeding reads hunger as a 0–300 fullness bar (300 is full). It restocks when the value has fallen below `hunger_threshold`. A character is skipped when they are dead, a skeleton, marked robotic, or their race's hunger rate is 0. Cooked food is an item whose function is normal food (`ITEM_FOOD`), or that `Item::isFood` accepts, and that `RaceData::canEat` accepts for the hungry character. An item whose full-charge amount is 0 is treated as not using charges, so a fresh stack with both charge fields at 0 still counts. A stack only counts as empty when the full-charge amount is set and the charges left are 0. Raw meat and other race-locked food (`ITEM_FOOD_RESTRICTED`) are left alone. Food inside an equipped backpack is counted, including when that backpack is not sitting in the character's own grid. The hungriest member is served first. Donors are chosen by how much of that food the hungry member can eat. Pieces the donor can eat are reserved first, up to `human_donor_reserve` for a person. That reserve does not grow because the donor is hungry, so a member at 186 with no food can take a meal from a squadmate who is also under 220 and is carrying more than the reserve. A donor whose hunger is lower than the recipient's is skipped. A pack animal keeps nothing unless it eats and is already under the threshold, in which case it keeps the target count. Each pass moves at most a few pieces, directly between inventories, including during combat. With debug logging on, a skipped donor is logged once for that hunger and reason, and again only when those change.

Looting keeps running while the squad is in a fight. The transfer is an inventory move, so it does not send anyone off to walk over to the body. It looks at characters who are dead, down, unconscious, knocked out, or playing dead, and who are not allies and not in the squad. Standing fighters, and people who are only crippled, are left alone. Loose items that are not still in someone's inventory are picked up too. A loose item owned by a living ally is left alone. An item sitting in a building the player owns is left alone, so storage is never looted back out. Bodies and loose items have to be inside the loot radius of a living member. Wanted loot is a whitelisted id, a weapon upgrade, a better armour piece, or gear that meets the stockpile grade. Weapons are compared with `Weapon::getCategory()` and `level_0_100`. The same category must already be equipped in the primary or secondary slot, and the new level must be strictly higher. Armour score is body-part coverage multiplied by cut, blunt, and pierce (harpoon) resistance. Stealth is not part of the score. Locked armour is never equipped. Hats, shirts, and boots are skipped when the race cannot wear them, and `RaceLimiter` plus the inventory section have to accept the piece. Animals are not given weapons or armour. The piece has to be a strictly better score for that slot; an empty armour slot is filled when the score is above zero and the cut/blunt average clears the armour floor. The old piece is taken off first. If the new piece is not worn afterwards, it is put back where it came from, and another piece is not pulled from a pack animal while an unequipped upgrade is already sitting on that member. The piece that was taken off goes back to the pack or the body even when it is below the stockpile grade. Spare gear at or above the grade, including pieces that were equipped on the body, and optionally always-loot items, move onto a pack animal that has room. A pack animal is an animal with an equipped backpack or a large storage section. The backpack is tried first. If nothing in the squad has room, the item stays where it was. With debug logging on, each pass writes a few lines when a fight is still going, a body is an ally or out of range, a piece is below the grade, nobody has room, or the item could not be taken off and given. Armour whose cut and blunt average is under `min_armor_resistance` is not stockpiled and is not auto-equipped, even when its manufacturer grade is Standard or better. A whitelisted id is still picked up onto someone with room.

Unloading runs only when a living member's current town is an outpost and that town's faction is the player (or the faction is missing and the storage itself is player-owned). `Town::isOutpost()` is what rejects a house you own inside an NPC town. A character with any assigned job, or whose current task is hauling or crafting, is skipped. That skip is logged once per character: `Unload: skipped <name>, has a job`. Storage is a finished, player-owned building whose function is resource storage or general storage. The buildings are scanned again every pass, so a box you just built is picked up. Raw meat and tools from pack animals and members with no job go into a resource box whose limited slot accepts them, added straight into that slot. Cooked food is never stored. If a matching box exists but has no free space, the stack stays where it was. General storage is used for raw food only when no box accepts that item and `allow_general_food` is on (it is off by default). Other crafting materials move only when a resource box accepts them, so trade goods such as teeth stay in the pack. Unequipped weapons and armour, including junk clothing, go to a weapon or armour box, or to general storage when `allow_general_gear` is on. Equipped gear stays. First aid kits, splints, and robotics kits stay.

Campfire collection runs on the same outpost check, every squad tick. It looks at finished, player-owned crafting buildings (campfires and stoves). Finished cooked food in the output is moved every pass, so the slot does not sit full. It goes first to the squad member who can eat it and is carrying the least, until each of them has `cooking.target_food_count`. Anything still in the output then goes to a pack animal, then to the character assigned to that fire, then to anyone with room. Raw input and a craft whose progress is still below full are left on the fire. The plugin does not start or finish a cook. The log says `Cooking: took N 'Cooked Meat' from '<campfire>' to <name>` and, for a full output, `Cooking: output full at '<campfire>', emptied`. On the next pass the assigned cook is left alone if they have gone back to work on their own. If they are still standing idle, the plugin asks them to rethink the current action and marks their task list for an update. It does not clear their jobs or add a new one. Feeding still shares cooked food, including from someone who is working. It does not take raw meat off a character who has a job. One pass moves a few stacks, from inventories and from equipped backpacks and animal packs. Each move is one remove and one add. The counts are units of that item, not stack objects. The add into a storage box passes the stack size once. The item object is set to 1 first, because the game treats that object as one unit and then adds the rest of the stack. Passing the stack size on an object that already held it stored 2N-1 (25 became 49). If a box still gains more than the animal lost, the extra units are removed, an error is logged, and unloading stops for the session. A refused add is put back once, into the same inventory, and is never dropped on the ground. When one matching box is full, the next stack uses the next matching box that has room. With debug logging on, each matching box logs whether it accepts the item, whether it has room, and how many it already holds.

The always-loot ids live in `looting.always_loot_ids`. An older save that still has them under `alwaysLootIds` is copied in when the current list is empty. Opening the page does not write the file. A later save will not replace a non-empty saved list with an empty one unless you removed the last item yourself. Click a title in Available items to add it, and click a title in All selected items to remove it. There is no separate Add or Remove step. Each click is saved immediately to `always-loot.json` next to the plugin. That file is the list this plugin reads at startup. Ids already in `mod-config.json` are copied into it once. A settings save that rewrites `mod-config.json` without the list does not clear it. The write replaces the file in one step so a crash cannot leave it half-written. The log says `Always-Loot: wrote N ids to <path>`. The ids are read when the plugin loads, before the page is opened. A settings load or save, a page rebuild, and closing the menu do not replace a saved list with an empty one. The scroll position stays where it was. The page does not call methods on a widget the menu has already removed, and it does not destroy that widget. It drops the pointer and builds again only while the menu pane is still there. The page is rebuilt when it is shown. A click does not rebuild the lists until the next frame, so a button is not destroyed while its click is still running. A later frame does not rebuild just because the root looks missing for a moment, and it does not use a saved menu pointer without finding the live page again. Each rebuild step is logged (`Always-Loot: step ...`). After a save, the log says how many ids were written and read back from the same file. If the pane has not been laid out yet, the lists are drawn on a fixed panel and rebuilt when the pane gets a real size. A build or fill that throws is logged in `RE_Kenshi_log.txt` (`Always-Loot:`) and is not passed back to Mod Config Menu, which would otherwise disable the page. After a few failed builds the page waits until you open it again.

## What is read from offsets

KenshiLib method calls are used wherever a method exists. A few plain fields are read at the byte offsets printed in the KenshiLib 0.5.0 headers, because those offsets belong to the game object and do not depend on this compiler's `std::string` layout:

| Field | Offset | Header |
| --- | --- | --- |
| `CombatClass::attackersH` | 0x1F8 | `kenshi/combat/CombatClass.h` |
| `CombatClass::threats` | 0x220 | same |
| `MedicalSystem::hunger` | 0x60 | `kenshi/MedicalSystem.h` |
| `MedicalSystem::blood` | 0x70 | `kenshi/MedicalSystem.h` |
| `InventorySection::width` / `height` | 0x30 / 0x34 | `kenshi/Inventory.h` |
| `InventorySection` equip / enabled | 0xB4, 0xD0 | `kenshi/Inventory.h` |
| `isInInventory`, `slotType`, `originalFullChargeAmount`, `chargesLeft`, `itemFunction`, `isEquipped`, `quantity` | 0xD8, 0x110, 0x114, 0x118, 0x124, 0x129, 0x12C | `kenshi/Item.h` |
| `Gear::level_0_100` | 0x224 | `kenshi/Gear.h` |
| `Armour` cut / blunt / pierce resistance | 0x228, 0x22C, 0x230 | `kenshi/Gear.h` |
| `RaceData::hungerRate` | 0x70 | `kenshi/RaceData.h` |
| `RaceData::robot` | 0x7C | `kenshi/RaceData.h` |
| `RaceData::noHats` / `noShirts` / `noShoes` | 0x7E, 0x7F, 0x80 | `kenshi/RaceData.h` |
| `Character::isCarryingSomething` | 0x348 | `kenshi/Character.h` |
| `ContainerItem::inventory` | 0x290 | `kenshi/Item.h` |

Lists already stored on the game (`getThings`, inventory sections, attackers, threats, the gamedata map, armour coverage) are read in place. The plugin does not build a new `lektor` for the game to fill on every query. Loot range uses one process-lifetime `lektor<RootObject*>` so `getObjectsWithinSphere` can reuse a single buffer. That buffer is not freed. `getCharactersWithinSphere` is not used. The squad's own attacker and threat lists are still the hostiles the fight is actually about.

The always-loot page walks `GameDataManager::_getAllData()` once and keeps the names until that map's size changes. Each row uses `GameData::name`, the title Kenshi shows. The `stringID` is stored in `mod-config.json` and is not used as the row label. If two different items share a title, those rows keep the title and add ` (1)`, ` (2)`, and so on, so the menu can tell them apart. The title stays first. A missing or unusable name is shown as "Unnamed item". A saved id whose item is not in the loaded list is shown as "Not loaded".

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
9. Put one cooked meal on a squad member and leave another member at hunger 186 with nothing. The hungry member should receive that meal when the donor is above the human reserve (the default reserve is 1, so the donor needs a second meal to give one away). A donor who is hungrier than 186 should keep their food. A skeleton should not receive food. Raw meat should stay put. With debug logging on, each skipped donor says why, including the reserve and the edible count.
10. With the squad out of combat, drop a higher grade of the weapon a member already has equipped, inside the loot radius. It should replace that weapon, and the old one should leave their inventory (back to the pack or the body). A different weapon type should not. An unarmed member should not be handed a weapon. Better armour for an empty or weaker slot should be equipped when the race can wear it. A piece that does not end up worn should not stay in a human inventory, and the pack should not lose a second one while the first is still loose.
11. On the Always-Loot page, click a title in the left list. It should move to the right list immediately, without an Add button, and stay there after you close the page, reopen it, and restart Kenshi. Click it on the right to remove it. The scroll position should not jump to the top. A piece that fails to equip is left alone after that, instead of being looted and returned every pass.
12. A Standard rag shirt, cloth shirt, or bandana should stay on the body: it should not be equipped onto an empty slot and it should not move onto a pack animal. A leather or metal piece of the same grade still should. Set Minimum armour resistance to 0 if you want every grade-qualified piece stockpiled again. An item on the always-loot list is still picked up.
13. Stand the squad inside one of your own outposts, with a raw-meat barrel or foul-raw-meat box and a camp chest. Raw meat on a pack animal should move into the meat box, not the camp chest, even when the chest is closer. If the meat box is full, the meat stays on the animal. With the general-storage fallback off, meat is not stored at all when you have no meat box. Unequipped weapons should still use a weapon box, or the camp chest when no box accepts them. An unfinished building is skipped. With debug logging on, the log lists each storage building and the chosen box for each item. A stack of 25 raw meat should arrive as 25, not 49. `Unload stopped for this session` should not appear on a normal fill. If it does, the line before it says the extra units were removed. A cook assigned to a campfire should keep the raw meat they picked up (`Unload: skipped <name>, has a job` once). Cooked meat in the campfire output should move onto the member with the least food. A full output should log `Cooking: output full at '<campfire>', emptied` and the cook should go back to work.

## Mod Config Menu

MCM is optional. The export is `MCM_Describe`. If Mod Config Menu is not installed, nothing calls it and `mod-config.json` is the whole interface. If it is installed, two pages are listed: **Kenshi Squad Manager** for the combat, healing, feeding, looting, armour, outpost, and cooking settings, and **Kenshi Squad Manager: Always-Loot** for the item picker. The header `shared/ModConfigMenu.h` is the API v6 header from [xxxLEOPARDxxx/LEOPARD-Kenshi-Plugins](https://github.com/xxxLEOPARDxxx/LEOPARD-Kenshi-Plugins). That repository does not ship a license file for the header. The credit is in the header comment and here. This plugin does not link `ModConfigMenu.dll`.

The settings page uses the v3 function rows, so values are not stored in an ini. Each change updates memory and is written to `mod-config.json`. v5 `defaultValue` supplies Reset. The plugin checks `api->version` before it calls a newer pointer.

The Always-Loot page needs API v4. It asks MCM for a custom area at 90 percent of the page and draws two lists in that area. The area is rebuilt each time the page is shown, and again if the pane had no size yet or the item catalog was still loading, so the lists are not left blank until a later open. It is an opaque panel and it is moved in front of the other widgets on that pane, so RE_Kenshi's own settings buttons do not paint over the headers. The search box filters the left list on every change, matching the in-game title and not the string id. The left list is available items, with a match count. One click adds that item to the right list. The right list is every selected item, sorted A to Z, with a count. One click there removes it. The lists keep their scroll position. There are no Add or Remove buttons. Each change is saved to `mod-config.json`. Opening the page does not save, and an empty list is not written over ids already in the file. Closing the page or switching away destroys those widgets. Older MCM builds show a note instead, and the ids can still be edited in the JSON file.

## Adding a module later

A new module is a class with `id()`, `onConfigLoaded()`, and `tick()`, registered next to the others in `src/plugin.cpp`. `tick()` receives the snapshot of the current squad only. Add a section to `mod-config.json` and a settings struct in `src/config.h`. The loader ignores unknown keys and only reads keys it knows. The saver rewrites the whole file from the struct, so a new key also has to be written in `SaveConfigFile`.

## License

GPL-3.0. KenshiLib headers and `KenshiLib.lib` stay where you installed them. They are not vendored in this repository.
