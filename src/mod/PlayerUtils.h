#pragma once

// Inventory helpers for Overdose, based on Meteor Client's player utilities
// (InvUtils, SlotUtils, FindItemResult).
// Meteor Client: https://github.com/MeteorDevelopment/meteor-client (GPL-3.0)

class Player;

namespace client::inv {

// Switch the selected hotbar slot to `slot` (0-8).
void swap(::Player& player, int slot);

// Registers the G test key: switches to a pickaxe in the hotbar, or back.
void registerTestKey();

} // namespace client::inv
