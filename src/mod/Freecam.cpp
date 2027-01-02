#include <chrono>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/input/KeyInputEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/deps/renderer/Camera.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"

namespace {
// Freecam moves only the render camera. The player body stays where it is, and
// Fly, Speed and Elytra Fly pause while Freecam is on.
bool  W, A, S, D, up, down;
float offX = 0, offY = 0, offZ = 0;
auto  last = std::chrono::steady_clock::now();

// LL_TYPE_INSTANCE_HOOK declares _AutoHookCount, used only by auto-register
// hooks. Manual hooks do not use it, so hide the unused-variable warning here.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
LL_TYPE_INSTANCE_HOOK(
    FreecamHook,
    ll::memory::HookPriority::Normal,
    LevelRendererPlayer,
    &LevelRendererPlayer::setupCamera,
    void,
    ::mce::Camera& camera,
    float          a
) {
    origin(camera, a);

    auto  now = std::chrono::steady_clock::now();
    float dt  = std::chrono::duration<float>(now - last).count();
    last      = now;

    // Show the player model where the body is while the camera is away.
    static bool was       = false;
    static int  savedView = 0;
    bool        on        = client::gui::featureOn("Freecam");
    if (auto ci = ll::service::getClientInstance(); ci && on != was) {
        auto& options = ci->getOptions();
        if (on) savedView = options.getPlayerViewPerspective();
        options.setPlayerViewPerspective(on ? 1 : savedView);
        was = on;
    }

    if (!on) {
        offX = offY = offZ = 0;
        W = A = S = D = up = down = false;
        return;
    }

    glm::mat4x4 m = *camera.viewMatrixStack->top()._m;

    float step = 12.0f * freecamSpeed * (dt > 0.1f ? 0.1f : dt); // blocks per second
    float side = (float(D) - float(A)) * step;
    float fwd  = (float(W) - float(S)) * step;

    offX += m[0][0] * side - m[0][2] * fwd;
    offY += m[1][0] * side - m[1][2] * fwd + (float(up) - float(down)) * step;
    offZ += m[2][0] * side - m[2][2] * fwd;

    // The renderer draws from its own stored camera position, so move that.
    Vec3& pos    = *this->mCameraPos;
    Vec3& target = *this->mCameraTargetPos;
    pos.x += offX, pos.y += offY, pos.z += offZ;
    target.x += offX, target.y += offY, target.z += offZ;
}
#pragma clang diagnostic pop
} // namespace

void registerFreecam() {
    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (FreecamHook::hook() == 0) {
        logger.info("Freecam hook installed");
    } else {
        logger.warn("Freecam: hook failed to install; Freecam will not work");
    }

    ll::event::EventBus::getInstance().emplaceListener<ll::event::KeyInputEvent>([](ll::event::KeyInputEvent& ev) {
        bool isDown = ev.isDown();
        if (!client::gui::featureOn("Freecam") || client::gui::menuShowing() || !client::gui::onHudScreen()) {
            W = A = S = D = up = down = false;
            return;
        }
        switch (ev.keyCode()) {
        case 'W': W = isDown; break;
        case 'A': A = isDown; break;
        case 'S': S = isDown; break;
        case 'D': D = isDown; break;
        case 32: up = isDown; break;
        case 16:
        case 160: down = isDown; break;
        default: return;
        }
        if (isDown) ev.cancel(); // keeps your body still
    });
}
