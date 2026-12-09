#pragma once

#include <kenshi/Enums.h>

class Character;
class Item;

namespace ksm
{

// Unequipped stacks with charges left. Quantity is the item count, not charges.
int CountKits(Character* who, ItemFunction type);

// Removes one kit when the donor would still keep at least keepMin kits.
// Returns null when there is no spare. The caller owns the returned item.
Item* TakeOneSpareKit(Character* donor, ItemFunction type, int keepMin);

}
