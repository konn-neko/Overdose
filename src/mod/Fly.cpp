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
bool fForward = false, fBack = false, fLeft = false, fRight = false, fUp = false, fDown = false;

// Fly moves the player's body. Freecam moves only the camera and owns the
// movement keys while it is on, so Fly pauses and clears its keys then.
bool flyActive() {
    return client::gui::featureOn("Fly") && !client::gui::featureOn("Freecam") && !client::gui::menuShowing();
}

// LL_TYPE_INSTANCE_HOOK declares _AutoHookCount, used only by auto-register
// hooks. Manual hooks do not use it, so hide the unused-variable warning here.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
LL_TYPE_INSTANCE_HOOK(
    FlyHook,
    ll::memory::HookPriority::Normal,
    Player,
    &Player::$normalTick,
    void
) {
    origin();
    auto ci = ll::service::getClientInstance();
    if (!ci || static_cast<Player*>(ci->getLocalPlayer()) != this) return;
    if (!flyActive()) return;
    if (client::gui::featureOn("Elytra Fly") && isGliding()) return;

    Vec2 const& rot     = getRotation(); // x = pitch, y = yaw, in degrees
    float       pitch   = rot.x * 0.0174533f, yaw = rot.y * 0.0174533f;
    float       forward = float(fForward) - float(fBack);
    float       side    = float(fRight) - float(fLeft);
    float       up      = float(fUp) - float(fDown);

    float cosPitch = std::cos(pitch);
    float x        = -std::sin(yaw) * cosPitch * forward - std::cos(yaw) * side;
    float y        = -std::sin(pitch) * forward + up;
    float z        = std::cos(yaw) * cosPitch * forward - std::sin(yaw) * side;
    float len      = std::sqrt(x * x + y * y + z * z);
    if (len > 1.0f) {
        x /= len;
        y /= len;
        z /= len;
    }

    Vec3& move = const_cast<Vec3&>(getPosDelta());
    move.x     = x * flySpeed;
    move.y     = y * flySpeed + 0.08f; // also cancels gravity
    move.z     = z * flySpeed;
}
#pragma clang diagnostic pop
} // namespace

void registerFly() {
    ll::event::EventBus::getInstance().emplaceListener<ll::event::KeyInputEvent>([](ll::event::KeyInputEvent& ev) {
        if (!flyActive() || !client::gui::onHudScreen()) {
            fForward = fBack = fLeft = fRight = fUp = fDown = false;
            return;
        }
        bool down = ev.isDown();
        switch (ev.keyCode()) {
        case 'W': fForward = down; break;
        case 'S': fBack = down; break;
        case 'A': fLeft = down; break;
        case 'D': fRight = down; break;
        case 32: fUp = down; break;
        case 16:
        case 160: fDown = down; break;
        default: return;
        }
    });

    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (FlyHook::hook() == 0) {
        logger.info("Fly hook installed");
    } else {
        logger.warn("Fly: hook failed to install; Fly will not work");
    }
}
