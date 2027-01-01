// Inventory helpers for Overdose, based on Meteor Client's player utilities
// (InvUtils, SlotUtils, FindItemResult).
// Meteor Client: https://github.com/MeteorDevelopment/meteor-client (GPL-3.0)
//
// This program is free software: you can redistribute it and/or modify it under
// the terms of the GNU General Public License as published by the Free Software
// Foundation, either version 3 of the License, or (at your option) any later
// version.

#include "mod/PlayerUtils.h"

#include <string>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/input/KeyInputEvent.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/ContainerID.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/player/PlayerInventory.h"
#include "mc/world/item/ItemStack.h"
#include "mod/ClickGui.h"

namespace client::inv {
namespace {
int testOriginalSlot = -1;
} // namespace

void swap(::Player& player, int slot) {
    if (slot < 0 || slot > 8) return;
    if (player.getSelectedItemSlot() == slot) return;
    player.mInventory->selectSlot(slot, ContainerID::Inventory);
}

void registerTestKey() {
    ll::event::EventBus::getInstance().emplaceListener<ll::event::KeyInputEvent>([](ll::event::KeyInputEvent& ev) {
        if (!ev.isDown() || ev.keyCode() != 'G') return;
        if (client::gui::menuShowing() || !client::gui::onHudScreen()) return;
        auto ci = ll::service::getClientInstance();
        if (!ci) return;
        auto* player = ci->getLocalPlayer();
        if (!player) return;
        if (testOriginalSlot >= 0) {
            int back = testOriginalSlot;
            testOriginalSlot = -1;
            swap(*player, back);
            return;
        }
        auto& inv = player->getInventory();
        for (int i = 0; i < 9; i++) {
            if (inv.getItem(i).getDescriptionId().find("pickaxe") == std::string::npos) continue;
            testOriginalSlot = player->getSelectedItemSlot();
            swap(*player, i);
            break;
        }
    });
}

} // namespace client::inv
