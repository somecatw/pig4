#pragma once

#include "item.h"

class MagnifierItem final : public Item
{
public:
    using Item::Item;
    ItemRoomAction roomAction() const override;
};
