#pragma once

#include <kenshi/Enums.h>

class Character;
class Item;

namespace ksm
{

// Unequipped stacks with charges left. Quantity is the item count, not charges.
int CountKits(Character* who, ItemFunction type);

// An unequipped spare kit that can be moved. Does not remove it.
// Returns null when the donor would drop to keepMin or below.
Item* TakeOneSpareKit(Character* donor, ItemFunction type, int keepMin);

}
