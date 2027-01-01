#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/world/actor/player/Player.h"
#include "mod/ClickGui.h"

namespace {
LL_TYPE_INSTANCE_HOOK(
    SpeedHook,
    ll::memory::HookPriority::Normal,
    Player,
    &Player::$normalTick,
    void
) {
    origin();
    auto ci = ll::service::getClientInstance();
    if (!ci || static_cast<Player*>(ci->getLocalPlayer()) != this) return;
    if (!client::gui::featureOn("Speed") || client::gui::featureOn("Freecam") || client::gui::featureOn("Fly") ||
        client::gui::menuShowing()) {
        return;
    }
    if (client::gui::featureOn("Elytra Fly") && isGliding()) return;
    Vec3& move = const_cast<Vec3&>(getPosDelta());
    move.x *= walkSpeed;
    move.z *= walkSpeed;
}
} // namespace

void registerSpeed() { SpeedHook::hook(); }
