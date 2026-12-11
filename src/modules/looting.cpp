#include "msvc_compat.h"

#include "modules/looting.h"

#include "config.h"
#include "game_read.h"
#include "grade.h"
#include "items.h"
#include "log.h"
#include "offsets.h"
#include "squad.h"
#include "squad_rules.h"

#include <stdio.h>

#include <kenshi/Enums.h>

#include <kenshi/Character.h>
#include <kenshi/GameData.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/util/hand.h>

#include <ogre/OgreVector3.h>

namespace
{

static const int kBudget = 8;
static const int kMembersPerPass = 4;
static const int kMaxBodies = 24;
static const int kMaxLoose = 24;
static const int kMaxHeld = 32;

struct HeldItem
{
    Item* item;
    Inventory* holder;
    Character* owner;
};

struct HeldScan
{
    Character* owner;
    HeldItem items[kMaxHeld];
    int count;
    bool unequippedOnly;
};

bool IsSquadPointer(const SquadSnapshot& squad, const Character* who)
{
    if (!who)
    {
        return false;
    }
    for (int i = 0; i < squad.memberCount; ++i)
    {
        if (squad.members[i].character == who)
        {
            return true;
        }
    }
    return false;
}

bool CanEquipGear(const SquadMember& member)
{
    return member.character && member.character->isValid() && !member.dead && !member.animal
        && !member.downed && !member.unconscious && !member.beingCarried;
}

const char* ItemStringId(Item* item)
{
    if (!item)
    {
        return 0;
    }
    GameData* data = item->getGameData();
    if (!data)
    {
        return 0;
    }
    const char* id = data->stringID.c_str();
    if (!id || !id[0])
    {
        return 0;
    }
    return id;
}

bool IsWhitelisted(Item* item, const LootingSettings& settings)
{
    if (!settings.alwaysLoot)
    {
        return false;
    }
    return ksm::WhitelistContains(settings.alwaysLootIds, ItemStringId(item));
}

bool ArmorPassesFloor(Item* item, const LootingSettings& settings)
{
    if (!ksm::IsArmorItem(item))
    {
        return true;
    }
    float cut = 0.0f;
    float blunt = 0.0f;
    ksm::ArmorResistances(item, &cut, &blunt);
    return ksm::ArmorMeetsMinimum(cut, blunt, (float)settings.minArmorResistance);
}

bool ShouldStockpile(Item* item, const LootingSettings& settings)
{
    if (!settings.stockpileToPackAnimals || !item)
    {
        return false;
    }
    // Thin clothing stays out of the pack whatever its manufacturer grade.
    // A whitelist id is still looted by the pickup path; it is not stockpiled
    // as armour when it is under the resistance floor.
    if (ksm::IsArmorItem(item) && !ArmorPassesFloor(item, settings))
    {
        return false;
    }
    if ((ksm::IsWeaponItem(item) || ksm::IsArmorItem(item)) && ksm::GearMeetsGrade(item, settings.minStockpileGrade))
    {
        return true;
    }
    return settings.stockpileAlwaysLoot && IsWhitelisted(item, settings);
}

bool SendToPack(Item* item, const LootingSettings& settings)
{
    if (!settings.stockpileToPackAnimals)
    {
        return false;
    }
    if (ksm::IsArmorItem(item) && !ArmorPassesFloor(item, settings))
    {
        return false;
    }
    if (ShouldStockpile(item, settings))
    {
        return true;
    }
    return settings.stockpileAlwaysLoot && IsWhitelisted(item, settings);
}

void CollectHeld(Item* item, Inventory* holder, void* user)
{
    HeldScan* scan = static_cast<HeldScan*>(user);
    if (!scan || !item || scan->count >= kMaxHeld)
    {
        return;
    }
    if (scan->unequippedOnly && (ksm::ReadU8(item, ksm::kItemEquipped) != 0 || ksm::ItemIsWorn(scan->owner, item)))
    {
        return;
    }
    scan->items[scan->count].item = item;
    scan->items[scan->count].holder = holder;
    scan->items[scan->count].owner = scan->owner;
    scan->count += 1;
}

int FillScan(Character* who, bool unequippedOnly, HeldScan* scan)
{
    scan->owner = who;
    scan->count = 0;
    scan->unequippedOnly = unequippedOnly;
    ksm::VisitCharacterItems(who, &CollectHeld, scan);
    return scan->count;
}

Character* BestWeaponUser(const SquadSnapshot& squad, Item* item)
{
    Character* best = 0;
    int bestGap = 0;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        if (!CanEquipGear(squad.members[i]) || !ksm::IsStrictlyBetterWeapon(squad.members[i].character, item))
        {
            continue;
        }
        int level = ksm::GearLevel(item);
        int gap = level;
        if (gap < 0)
        {
            gap = 0;
        }
        if (!best || gap > bestGap)
        {
            best = squad.members[i].character;
            bestGap = gap;
        }
    }
    return best;
}

float WornArmorScore(Character* who, int slot)
{
    if (!who || slot < 0)
    {
        return -1.0f;
    }
    Inventory* inv = who->getInventory();
    if (!inv)
    {
        return -1.0f;
    }
    InventorySection* section = inv->getSectionOfType((AttachSlot)slot);
    if (!section)
    {
        return -1.0f;
    }
    int width = ksm::ReadI32(section, ksm::kSectionWidth);
    int height = ksm::ReadI32(section, ksm::kSectionHeight);
    if (width <= 0 || height <= 0 || width > 64 || height > 64)
    {
        return -1.0f;
    }
    bool equippedSection = ksm::ReadU8(section, ksm::kSectionEquip) != 0;
    float worn = -1.0f;
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            Item* owned = section->getItemAt(x, y);
            if (!owned)
            {
                continue;
            }
            if (ksm::ReadU8(owned, ksm::kItemEquipped) == 0 && !equippedSection)
            {
                continue;
            }
            if (ksm::ArmorSlot(owned) != slot)
            {
                continue;
            }
            float score = ksm::ArmorScore(owned);
            if (score > worn)
            {
                worn = score;
            }
        }
    }
    return worn;
}

Character* BestArmorUser(const SquadSnapshot& squad, Item* item)
{
    int slot = ksm::ArmorSlot(item);
    if (slot < 0)
    {
        return 0;
    }
    float candidate = ksm::ArmorScore(item);
    if (candidate <= 0.0f)
    {
        return 0;
    }
    Character* best = 0;
    float bestGain = 0.0f;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        Character* who = squad.members[i].character;
        if (!CanEquipGear(squad.members[i]) || !ksm::CanWearArmor(who, item))
        {
            continue;
        }
        float worn = WornArmorScore(who, slot);
        if (!ksm::ArmorIsUpgrade(worn, candidate))
        {
            continue;
        }
        float gain = candidate - (worn < 0.0f ? 0.0f : worn);
        if (!best || gain > bestGain)
        {
            best = who;
            bestGain = gain;
        }
    }
    return best;
}

Character* PackWithRoom(const SquadSnapshot& squad, Item* item)
{
    Character* best = 0;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        Character* who = squad.members[i].character;
        if (!who || squad.members[i].dead || !ksm::IsPackAnimal(who))
        {
            continue;
        }
        if (!ksm::HasRoomFor(who, item))
        {
            continue;
        }
        best = who;
        break;
    }
    return best;
}

Character* AnyWithRoom(const SquadSnapshot& squad, Item* item)
{
    Character* pack = PackWithRoom(squad, item);
    if (pack)
    {
        return pack;
    }
    for (int i = 0; i < squad.memberCount; ++i)
    {
        Character* who = squad.members[i].character;
        if (!who || squad.members[i].dead || squad.members[i].animal)
        {
            continue;
        }
        if (ksm::HasRoomFor(who, item))
        {
            return who;
        }
    }
    return 0;
}

static const int kFailedCap = 64;
Item* g_failedEquip[kFailedCap];
int g_failedCount = 0;

bool EquipAlreadyFailed(Item* item)
{
    if (!item)
    {
        return false;
    }
    for (int i = 0; i < g_failedCount; ++i)
    {
        if (g_failedEquip[i] == item)
        {
            return true;
        }
    }
    return false;
}

void RememberEquipFail(Item* item)
{
    if (!item || EquipAlreadyFailed(item) || g_failedCount >= kFailedCap)
    {
        return;
    }
    g_failedEquip[g_failedCount] = item;
    g_failedCount += 1;
}

bool SendGear(Character* current, Item* item, Character* sink)
{
    if (!current || !sink || !item || current == sink || !sink->isValid())
    {
        return false;
    }
    if (!ksm::HasRoomFor(sink, item))
    {
        return false;
    }
    Inventory* holder = ksm::InventoryHolding(current, item);
    if (!holder)
    {
        return false;
    }
    return ksm::MoveItem(current, holder, item, sink, 1, ksm::XFER_LOOT) != 0;
}

bool GiveAndMaybeEquip(Character* from, Inventory* holder, Item* item, Character* to, bool equip, Character* parkDisplaced, int* budget)
{
    if (!to || !item || !budget || *budget <= 0 || ksm::TransfersHalted(ksm::XFER_LOOT))
    {
        return false;
    }
    if (ksm::InPlayerBuilding(item))
    {
        return false;
    }
    if (equip && EquipAlreadyFailed(item))
    {
        return false;
    }
    int howMany = 1;
    if (!equip && !ksm::IsWeaponItem(item) && !ksm::IsArmorItem(item))
    {
        howMany = -1;
    }
    Item* placed = item;
    if (from != to)
    {
        if (!ksm::HasRoomFor(to, item))
        {
            return false;
        }
        placed = ksm::MoveItem(from, holder, item, to, howMany, ksm::XFER_LOOT);
        if (!placed)
        {
            return false;
        }
    }
    if (equip)
    {
        Item* displaced = 0;
        bool equipped = ksm::EquipOwnedItem(to, placed, &displaced);
        if (!ksm::KeepGearAfterTransfer(true, equipped))
        {
            RememberEquipFail(item);
            RememberEquipFail(placed);
            Character* sink = 0;
            if (from && from != to)
            {
                sink = from;
            }
            else if (!from && parkDisplaced && parkDisplaced != to)
            {
                sink = parkDisplaced;
            }
            if (sink && SendGear(to, placed, sink))
            {
                ksm::Logf(ksm::LOG_DEBUG, "Gear did not equip. It was put back so it is not hoarded.");
            }
            else if (sink)
            {
                ksm::Logf(ksm::LOG_DEBUG, "Gear did not equip, and it could not be returned.");
            }
            else
            {
                ksm::Logf(ksm::LOG_DEBUG, "Gear did not equip. It is still in inventory.");
            }
            return false;
        }
        if (displaced)
        {
            bool returned = false;
            if (parkDisplaced && parkDisplaced != to)
            {
                returned = SendGear(to, displaced, parkDisplaced);
            }
            if (!returned && from && from != to && from != parkDisplaced)
            {
                returned = SendGear(to, displaced, from);
            }
            if (returned)
            {
                ksm::Logf(ksm::LOG_DEBUG, "Returned the replaced piece so it is not left in inventory.");
            }
            else
            {
                ksm::Logf(ksm::LOG_DEBUG, "The replaced piece is loose in inventory. No room to return it.");
            }
        }
    }
    *budget -= 1;
    return true;
}

bool OwnedByLivingAlly(Item* item, const SquadSnapshot& squad, Character* reference)
{
    if (!item)
    {
        return false;
    }
    const hand& owner = item->getProperOwner();
    if (owner.isNull())
    {
        return false;
    }
    Character* who = owner.getCharacter();
    if (!who || !who->isValid() || who->isDead() || who->isDown())
    {
        return false;
    }
    if (IsSquadPointer(squad, who))
    {
        return true;
    }
    return reference && reference->_NV_isAlly(who, false);
}

bool CanLootBody(Character* body)
{
    if (!body || !body->isValid())
    {
        return false;
    }
    if (body->isDead() || body->isDown() || body->isUnconcious())
    {
        return true;
    }
    ProneState prone = body->getProneState();
    return prone == PS_KO || prone == PS_PLAYING_DEAD;
}

struct PassLog
{
    int left;
    bool notedStanding;
};

void NoteSkip(PassLog* log, const char* text)
{
    if (!log || log->left <= 0 || !text || !ksm::DebugLoggingEnabled())
    {
        return;
    }
    ksm::Logf(ksm::LOG_DEBUG, "%s", text);
    log->left -= 1;
}

void NoteLowGrade(PassLog* log, int level, int minGrade)
{
    if (!log || log->left <= 0 || !ksm::DebugLoggingEnabled())
    {
        return;
    }
    char line[192];
    if (level < 0)
    {
        sprintf(line, "Skipped gear with no readable level. %s starts at %d.",
            ksm::GradeName(minGrade), ksm::GradeFloor(minGrade));
    }
    else
    {
        sprintf(line, "Skipped %s gear (level %d). %s starts at %d.",
            ksm::GradeName(ksm::GradeIndexFromLevel(level)), level,
            ksm::GradeName(minGrade), ksm::GradeFloor(minGrade));
    }
    ksm::Logf(ksm::LOG_DEBUG, "%s", line);
    log->left -= 1;
}

struct PendingWant
{
    Character* who;
    int armorSlot;
    bool foundWeapon;
    bool foundArmor;
};

void PendingVisit(Item* item, Inventory*, void* user)
{
    PendingWant* want = static_cast<PendingWant*>(user);
    if (!want || !item || ksm::ItemIsWorn(want->who, item))
    {
        return;
    }
    if (!want->foundWeapon && ksm::IsWeaponItem(item) && ksm::IsStrictlyBetterWeapon(want->who, item))
    {
        want->foundWeapon = true;
    }
    if (!want->foundArmor && want->armorSlot >= 0 && ksm::IsArmorItem(item) && ksm::ArmorSlot(item) == want->armorSlot)
    {
        if (ksm::ArmorIsUpgrade(WornArmorScore(want->who, want->armorSlot), ksm::ArmorScore(item)))
        {
            want->foundArmor = true;
        }
    }
}

bool HasPendingWeapon(Character* who)
{
    if (!who)
    {
        return false;
    }
    PendingWant want;
    want.who = who;
    want.armorSlot = -1;
    want.foundWeapon = false;
    want.foundArmor = false;
    ksm::VisitCharacterItems(who, &PendingVisit, &want);
    return want.foundWeapon;
}

bool HasPendingArmor(Character* who, int slot)
{
    if (!who || slot < 0)
    {
        return false;
    }
    PendingWant want;
    want.who = who;
    want.armorSlot = slot;
    want.foundWeapon = false;
    want.foundArmor = false;
    ksm::VisitCharacterItems(who, &PendingVisit, &want);
    return want.foundArmor;
}

}

LootingModule::LootingModule()
    : lastCheckMs_(0)
    , scanCursor_(0)
{
}

const char* LootingModule::id() const
{
    return "looting";
}

void LootingModule::onConfigLoaded(const PluginConfig&)
{
}

void LootingModule::tick(const TickContext& ctx)
{
    if (!ctx.squad || !ctx.config || !ctx.config->looting.enabled)
    {
        return;
    }
    const LootingSettings& settings = ctx.config->looting;
    if (lastCheckMs_ != 0 && ctx.nowMs - lastCheckMs_ < (unsigned int)settings.checkIntervalMs)
    {
        return;
    }
    lastCheckMs_ = ctx.nowMs;
    if (ksm::TransfersHalted(ksm::XFER_LOOT))
    {
        return;
    }
    ksm::ResetTransferLog(ksm::XFER_LOOT);

    PassLog skips;
    skips.left = 8;
    skips.notedStanding = false;
    if (ctx.squad->inFight)
    {
        NoteSkip(&skips, "The squad is still in a fight. Searching downed, unconscious, and dead bodies anyway.");
    }

    const SquadSnapshot& squad = *ctx.squad;
    int budget = kBudget;
    Character* reference = 0;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        if (squad.members[i].character && !squad.members[i].dead && squad.members[i].character->isValid())
        {
            reference = squad.members[i].character;
            break;
        }
    }
    if (!reference)
    {
        return;
    }

    if (squad.memberCount > 0)
    {
        if (scanCursor_ < 0 || scanCursor_ >= squad.memberCount)
        {
            scanCursor_ = 0;
        }
        int scanned = 0;
        for (int step = 0; step < squad.memberCount && scanned < kMembersPerPass && budget > 0; ++step)
        {
            int index = (scanCursor_ + step) % squad.memberCount;
            const SquadMember& member = squad.members[index];
            if (!member.character || member.dead)
            {
                continue;
            }
            scanned += 1;

            Character* bodies[kMaxBodies];
            int bodyCount = ksm::GatherNearbyBodies(member.position, (float)settings.lootRadiusM, bodies, kMaxBodies);
            for (int b = 0; b < bodyCount && budget > 0; ++b)
            {
                Character* body = bodies[b];
                if (!body || !body->isValid() || IsSquadPointer(squad, body))
                {
                    continue;
                }
                if (!CanLootBody(body))
                {
                    if (!skips.notedStanding)
                    {
                        NoteSkip(&skips, "Left standing fighters alone. Only downed, unconscious, or dead bodies are searched.");
                        skips.notedStanding = true;
                    }
                    continue;
                }
                if (reference->_NV_isAlly(body, false))
                {
                    NoteSkip(&skips, "Skipped a downed ally.");
                    continue;
                }
                Ogre::Vector3 bodyPos = body->_NV_getPosition();
                Vec3 at;
                at.x = bodyPos.x;
                at.y = bodyPos.y;
                at.z = bodyPos.z;
                float distance = ksm::DistanceSquared(member.position, at);
                float radius = (float)settings.lootRadiusM;
                if (distance > radius * radius)
                {
                    NoteSkip(&skips, "A downed body is outside the loot radius.");
                    continue;
                }
                HeldScan scan;
                FillScan(body, false, &scan);
                for (int n = 0; n < scan.count && budget > 0; ++n)
                {
                    Item* item = scan.items[n].item;
                    if (!item)
                    {
                        continue;
                    }
                    Character* weaponUser = (settings.autoEquipWeapons && ksm::IsWeaponItem(item)) ? BestWeaponUser(squad, item) : 0;
                    Character* armorUser = (settings.autoEquipArmor && ksm::IsArmorItem(item) && ArmorPassesFloor(item, settings)) ? BestArmorUser(squad, item) : 0;
                    if (weaponUser)
                    {
                        if (GiveAndMaybeEquip(body, scan.items[n].holder, item, weaponUser, true, PackWithRoom(squad, item), &budget))
                        {
                            ksm::Logf(ksm::LOG_DEBUG, "Equipped a higher-grade weapon of the same type.");
                        }
                        else
                        {
                            NoteSkip(&skips, "Could not unequip, remove, or give this weapon.");
                        }
                        continue;
                    }
                    if (armorUser)
                    {
                        if (GiveAndMaybeEquip(body, scan.items[n].holder, item, armorUser, true, PackWithRoom(squad, item), &budget))
                        {
                            ksm::Logf(ksm::LOG_DEBUG, "Equipped higher-coverage armour.");
                        }
                        else
                        {
                            NoteSkip(&skips, "Could not unequip, remove, or give this armour.");
                        }
                        continue;
                    }
                    if (!IsWhitelisted(item, settings) && !ShouldStockpile(item, settings))
                    {
                        if (settings.stockpileToPackAnimals
                            && (ksm::IsWeaponItem(item) || ksm::IsArmorItem(item))
                            && !ksm::GearMeetsGrade(item, settings.minStockpileGrade))
                        {
                            NoteLowGrade(&skips, ksm::GearLevel(item), settings.minStockpileGrade);
                        }
                        continue;
                    }
                    Character* dest = SendToPack(item, settings) ? PackWithRoom(squad, item) : 0;
                    if (!dest)
                    {
                        dest = AnyWithRoom(squad, item);
                    }
                    if (!dest)
                    {
                        NoteSkip(&skips, "No squad member or pack animal has room for this item.");
                        continue;
                    }
                    if (GiveAndMaybeEquip(body, scan.items[n].holder, item, dest, false, 0, &budget))
                    {
                        ksm::Logf(ksm::LOG_DEBUG, "Looted an item onto the squad.");
                    }
                    else
                    {
                        NoteSkip(&skips, "Could not unequip, remove, or give this item.");
                    }
                }
            }

            Item* loose[kMaxLoose];
            int looseCount = ksm::GatherNearbyLoose(member.position, (float)settings.lootRadiusM, loose, kMaxLoose);
            for (int n = 0; n < looseCount && budget > 0; ++n)
            {
                Item* item = loose[n];
                if (!item || OwnedByLivingAlly(item, squad, reference) || ksm::InPlayerBuilding(item))
                {
                    continue;
                }
                Ogre::Vector3 itemPos = item->_NV_getPosition();
                Vec3 at;
                at.x = itemPos.x;
                at.y = itemPos.y;
                at.z = itemPos.z;
                float radius = (float)settings.lootRadiusM;
                if (ksm::DistanceSquared(member.position, at) > radius * radius)
                {
                    continue;
                }
                Character* weaponUser = (settings.autoEquipWeapons && ksm::IsWeaponItem(item)) ? BestWeaponUser(squad, item) : 0;
                Character* armorUser = (settings.autoEquipArmor && ksm::IsArmorItem(item) && ArmorPassesFloor(item, settings)) ? BestArmorUser(squad, item) : 0;
                if (weaponUser)
                {
                    GiveAndMaybeEquip(0, 0, item, weaponUser, true, PackWithRoom(squad, item), &budget);
                    continue;
                }
                if (armorUser)
                {
                    GiveAndMaybeEquip(0, 0, item, armorUser, true, PackWithRoom(squad, item), &budget);
                    continue;
                }
                if (!IsWhitelisted(item, settings) && !ShouldStockpile(item, settings))
                {
                    continue;
                }
                Character* dest = SendToPack(item, settings) ? PackWithRoom(squad, item) : 0;
                if (!dest)
                {
                    dest = AnyWithRoom(squad, item);
                }
                GiveAndMaybeEquip(0, 0, item, dest, false, 0, &budget);
            }
        }
        scanCursor_ = (scanCursor_ + (scanned > 0 ? scanned : 1)) % squad.memberCount;
    }

    for (int i = 0; i < squad.memberCount && budget > 0; ++i)
    {
        Character* who = squad.members[i].character;
        if (!who || squad.members[i].dead)
        {
            continue;
        }
        HeldScan scan;
        FillScan(who, true, &scan);
        for (int n = 0; n < scan.count && budget > 0; ++n)
        {
            Item* item = scan.items[n].item;
            if (!item)
            {
                continue;
            }
            if (settings.autoEquipWeapons && ksm::IsWeaponItem(item))
            {
                Character* dest = 0;
                if (CanEquipGear(squad.members[i]) && ksm::IsStrictlyBetterWeapon(who, item))
                {
                    dest = who;
                }
                else
                {
                    dest = BestWeaponUser(squad, item);
                }
                if (dest && dest != who && HasPendingWeapon(dest))
                {
                    ksm::Logf(ksm::LOG_DEBUG, "Left a weapon where it is. That member already has an unequipped upgrade.");
                    continue;
                }
                Character* park = (who == dest) ? PackWithRoom(squad, item) : who;
                if (dest && GiveAndMaybeEquip(who, scan.items[n].holder, item, dest, true, park, &budget))
                {
                    ksm::Logf(ksm::LOG_DEBUG, "Equipped a higher-grade weapon of the same type.");
                }
                else if (dest && dest != who)
                {
                    break;
                }
                if (dest)
                {
                    continue;
                }
            }
            if (settings.autoEquipArmor && ksm::IsArmorItem(item) && ArmorPassesFloor(item, settings))
            {
                Character* dest = BestArmorUser(squad, item);
                if (dest && dest != who && HasPendingArmor(dest, ksm::ArmorSlot(item)))
                {
                    ksm::Logf(ksm::LOG_DEBUG, "Left armour where it is. That member already has an unequipped upgrade.");
                }
                else
                {
                    Character* park = (who == dest) ? PackWithRoom(squad, item) : who;
                    if (dest && GiveAndMaybeEquip(who, scan.items[n].holder, item, dest, true, park, &budget))
                    {
                        ksm::Logf(ksm::LOG_DEBUG, "Equipped higher-coverage armour.");
                    }
                    else if (dest && dest != who)
                    {
                        break;
                    }
                }
            }
        }
    }

    if (!settings.stockpileToPackAnimals)
    {
        return;
    }
    for (int i = 0; i < squad.memberCount && budget > 0; ++i)
    {
        Character* who = squad.members[i].character;
        if (!who || squad.members[i].dead || ksm::IsPackAnimal(who))
        {
            continue;
        }
        HeldScan scan;
        FillScan(who, true, &scan);
        for (int n = 0; n < scan.count && budget > 0; ++n)
        {
            Item* item = scan.items[n].item;
            if (!ShouldStockpile(item, settings))
            {
                continue;
            }
            if (settings.autoEquipWeapons && ksm::IsStrictlyBetterWeapon(who, item))
            {
                continue;
            }
            Character* pack = PackWithRoom(squad, item);
            if (!pack)
            {
                continue;
            }
            if (GiveAndMaybeEquip(who, scan.items[n].holder, item, pack, false, 0, &budget))
            {
                ksm::Logf(ksm::LOG_DEBUG, "Moved spare gear onto a pack animal.");
            }
        }
    }
    ksm::LogTransferTick(ksm::XFER_LOOT);
}
