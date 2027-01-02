#include <cmath>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/input/KeyInputEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/core/math/Vec2.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/world/actor/player/Player.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"

namespace {
bool eForward = false, eUp = false, eDown = false;

// Hooked on Player, so both the client copy and the hidden single-player server
// copy of the player get the same movement.
// LL_TYPE_INSTANCE_HOOK declares _AutoHookCount, used only by auto-register
// hooks. Manual hooks do not use it, so hide the unused-variable warning here.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
LL_TYPE_INSTANCE_HOOK(
    ElytraHook,
    ll::memory::HookPriority::Normal,
    Player,
    &Player::$normalTick,
    void
) {
    origin();
    if (!client::gui::featureOn("Elytra Fly") || client::gui::featureOn("Freecam") || !isGliding()) return;

    Vec2 const& rot   = getRotation(); // x = pitch, y = yaw, in degrees
    float       pitch = rot.x * 0.0174533f, yaw = rot.y * 0.0174533f;
    float       speed = eForward && !client::gui::menuShowing() ? elytraSpeed : 0.0f;

    Vec3& move = const_cast<Vec3&>(getPosDelta());
    move.x     = -std::sin(yaw) * std::cos(pitch) * speed;
    move.z     = std::cos(yaw) * std::cos(pitch) * speed;
    move.y     = -std::sin(pitch) * speed + 0.08f; // also cancels gravity
    if (eUp) move.y += 0.5f;
    if (eDown) move.y -= 0.5f;
}
#pragma clang diagnostic pop
} // namespace

void registerElytraFly() {
    auto& bus = ll::event::EventBus::getInstance();

    bus.emplaceListener<ll::event::KeyInputEvent>([](ll::event::KeyInputEvent& ev) {
        if (client::gui::menuShowing() || !client::gui::onHudScreen()) {
            eForward = eUp = eDown = false;
            return;
        }
        int key = ev.keyCode();
        if (key == 'W') eForward = ev.isDown();
        if (key == 'R') eUp = ev.isDown();
        if (key == 16 || key == 160) eDown = ev.isDown();
    });

    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (ElytraHook::hook() == 0) {
        logger.info("Elytra Fly hook installed");
    } else {
        logger.warn("Elytra Fly: hook failed to install; Elytra Fly will not work");
    }
}
