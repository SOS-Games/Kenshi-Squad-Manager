#include "msvc_compat.h"

#include "kits.h"

#include "game_read.h"
#include "offsets.h"

#include <kenshi/Character.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>

namespace ksm
{
namespace
{

static const int kMaxStacks = 128;
static const int kMaxSeen = 256;

struct KitStack
{
    Item* item;
    int quantity;
};

bool AlreadySeen(Item** seen, int seenCount, Item* item)
{
    for (int i = 0; i < seenCount; ++i)
    {
        if (seen[i] == item)
        {
            return true;
        }
    }
    return false;
}

int CollectKits(Character* who, ItemFunction type, KitStack* out, int maxOut, int* total)
{
    int count = 0;
    *total = 0;
    if (!who || !out || maxOut <= 0)
    {
        return 0;
    }

    Inventory* inventory = who->_NV_getInventory();
    if (!inventory)
    {
        return 0;
    }

    lektor<InventorySection*>& sections = inventory->getAllSections();
    LektorView<InventorySection*> view = ViewLektor<InventorySection*>(&sections);
    Item* seen[kMaxSeen];
    int seenCount = 0;

    for (unsigned int s = 0; s < view.count; ++s)
    {
        InventorySection* section = view.data[s];
        if (!section)
        {
            continue;
        }
        int width = ReadI32(section, kSectionWidth);
        int height = ReadI32(section, kSectionHeight);
        if (width <= 0 || height <= 0 || width > 64 || height > 64)
        {
            continue;
        }

        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                Item* item = section->getItemAt(x, y);
                if (!item || AlreadySeen(seen, seenCount, item))
                {
                    continue;
                }
                if (seenCount < kMaxSeen)
                {
                    seen[seenCount] = item;
                    seenCount += 1;
                }
                if (ReadI32(item, kItemFunction) != (int)type)
                {
                    continue;
                }
                if (ReadFloat(item, kItemCharges) <= 0.0f)
                {
                    continue;
                }
                int quantity = ReadI32(item, kItemQuantity);
                if (quantity < 1)
                {
                    quantity = 1;
                }
                *total += quantity;
                // Equipped kits still count as "has a kit", but they are not spares.
                if (ReadU8(item, kItemEquipped) != 0)
                {
                    continue;
                }
                if (count < maxOut)
                {
                    out[count].item = item;
                    out[count].quantity = quantity;
                    count += 1;
                }
            }
        }
    }
    return count;
}

}

int CountKits(Character* who, ItemFunction type)
{
    KitStack stacks[kMaxStacks];
    int total = 0;
    CollectKits(who, type, stacks, kMaxStacks, &total);
    return total;
}

Item* TakeOneSpareKit(Character* donor, ItemFunction type, int keepMin)
{
    if (!donor || keepMin < 0)
    {
        return 0;
    }

    KitStack stacks[kMaxStacks];
    int total = 0;
    int count = CollectKits(donor, type, stacks, kMaxStacks, &total);
    if (count <= 0 || total <= keepMin)
    {
        return 0;
    }

    Inventory* inventory = donor->_NV_getInventory();
    if (!inventory || !stacks[0].item)
    {
        return 0;
    }
    return inventory->_NV_removeItemDontDestroy_returnsItem(stacks[0].item, 1, true);
}

}
