#include <string>

#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/player/PlayerInventory.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/item/enchanting/Enchant.h"
#include "mc/world/item/enchanting/EnchantUtils.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"
#include "mod/PlayerUtils.h"

namespace {
// Score a hotbar item for the block being mined: base speed, Efficiency,
// Fortune for ores and Silk Touch for fragile blocks.
float score(ItemStack const& stack, Block const& block) {
    if (stack.isNull() || !stack.mItem) return 1.0f;
    std::string name  = block.getTypeName();
    float       speed = stack.mItem->getDestroySpeed(stack, block);
    float       total = speed;
    int eff = EnchantUtils::getEnchantLevel(Enchant::Type::Efficiency, stack);
    if (speed > 1.0f) total += eff > 0 ? float(eff * eff + 1) : 0.0f;
    if (stack.mItem->canDestroySpecial(block)) total += 1000.0f;

    bool ore     = name.ends_with("_ore") || name == "minecraft:ancient_debris";
    bool fragile = name.find("glass") != std::string::npos || name.ends_with(":ice") || name.ends_with("_ice")
                || name.ends_with(":bookshelf") || name.ends_with(":ender_chest");
    if (ore && speed > 1.0f) total += 500.0f * EnchantUtils::getEnchantLevel(Enchant::Type::Fortune, stack);
    if (fragile && EnchantUtils::getEnchantLevel(Enchant::Type::SilkTouch, stack) > 0) total += 2000.0f;
    return total;
}

// LL_TYPE_INSTANCE_HOOK declares _AutoHookCount, used only by auto-register
// hooks. Manual hooks do not use it, so hide the unused-variable warning here.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
LL_TYPE_INSTANCE_HOOK(
    AutoToolHook,
    ll::memory::HookPriority::Normal,
    GameMode,
    &GameMode::$startDestroyBlock,
    bool,
    ::BlockPos const& pos,
    uchar             face,
    bool&             destroyed
) {
    auto    ci     = ll::service::getClientInstance();
    Player& player = mPlayer;
    if (ci && client::gui::featureOn("Auto Tool") && &player == static_cast<Player*>(ci->getLocalPlayer())) {
        Block const& block = player.getDimensionBlockSource().getBlock(pos);
        auto&        items = player.getInventory();
        int          best  = player.getSelectedItemSlot();
        float        top   = score(items.getItem(best), block);
        for (int i = 0; i <= 8; i++) {
            float value = score(items.getItem(i), block);
            if (value > top) top = value, best = i;
        }
        if (best != player.getSelectedItemSlot()) client::inv::swap(player, best);
    }
    return origin(pos, face, destroyed);
}
#pragma clang diagnostic pop
} // namespace

void registerAutoTool() {
    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (AutoToolHook::hook() == 0) {
        logger.info("Auto Tool hook installed");
    } else {
        logger.warn("Auto Tool: hook failed to install; Auto Tool will not work");
    }
}
