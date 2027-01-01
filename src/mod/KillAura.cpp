#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/multiplayer/ClientLevel.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/actor/ActorCategory.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/Level.h"
#include "mod/ClickGui.h"
#include "mod/PlayerUtils.h"

namespace {
bool isSword(ItemStack const& stack) {
    if (stack.isNull() || !stack.mItem) return false;
    return stack.mItem->getDescriptionId().find("sword") != std::string::npos;
}

int swordSlot(Player& player) {
    auto& inv = player.getInventory();
    for (int i = 0; i < 9; i++)
        if (isSword(inv.getItem(i))) return i;
    return -1;
}
} // namespace

void registerKillAura() {
    ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientLevelTickEvent>(
        [](ll::event::ClientLevelTickEvent&) {
            static int cooldown = 0;
            if (cooldown > 0) --cooldown;
            auto ci = ll::service::getClientInstance();
            if (!ci || !client::gui::featureOn("Kill Aura")) return;
            auto* player = ci->getLocalPlayer();
            if (!player || !player->isAlive()) return;
            auto* level = ci->getLevel();
            if (!level) return;
            if (cooldown > 0) return;

            Vec3 const&                           at = player->getPosition();
            std::vector<std::pair<float, Actor*>> targets;
            for (Actor* actor : level->getRuntimeActorList()) {
                if (!actor || actor == static_cast<Actor*>(player) || actor->isPlayer() || !actor->isAlive()) continue;
                if (!actor->hasCategory(ActorCategory::Mob)) continue;
                std::string const& type = actor->getTypeName();
                if (!killAuraMobs.count(type) && !killAuraMobs.count("minecraft:" + type)) continue;
                if (killAuraIgnoreBabies && actor->isBaby()) continue;
                if (killAuraIgnoreTamed && actor->isTame()) continue;
                if (killAuraIgnoreNamed && !actor->getNameTag().empty()) continue;
                Vec3 const& pos  = actor->getPosition();
                float       dx   = pos.x - at.x;
                float       dy   = pos.y - at.y;
                float       dz   = pos.z - at.z;
                float       dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (dist > killAuraRange) continue;
                targets.push_back({dist, actor});
            }
            if (targets.empty()) return;
            std::sort(targets.begin(), targets.end(), [](auto& a, auto& b) { return a.first < b.first; });

            int saved = player->getSelectedItemSlot();
            int sword = killAuraAutoSwitch ? swordSlot(*player) : -1;
            if (sword >= 0 && sword != saved) client::inv::swap(*player, sword);

            int limit = std::max(1, killAuraMaxTargets);
            for (int i = 0; i < limit && i < static_cast<int>(targets.size()); i++)
                player->mGameMode->$attack(*targets[i].second, targets[i].second->getPosition());

            if (sword >= 0 && sword != saved) client::inv::swap(*player, saved);
            cooldown = std::max(1, killAuraDelay);
        }
    );
}
