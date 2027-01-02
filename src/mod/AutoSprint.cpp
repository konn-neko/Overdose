// Sprint input approach adapted from BedrockTools (MIT License, Copyright (c) 2026 RadiantByte)
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/ecs/gamerefs_entity/EntityContext.h"
#include "mc/entity/components/MoveInputComponent.h"
#include "mc/world/actor/player/Player.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"

namespace {
// LL_TYPE_INSTANCE_HOOK declares _AutoHookCount, used only by auto-register
// hooks. Manual hooks do not use it, so hide the unused-variable warning here.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
LL_TYPE_INSTANCE_HOOK(
    AutoSprintHook,
    ll::memory::HookPriority::Normal,
    Player,
    &Player::$normalTick,
    void
) {
    auto ci = ll::service::getClientInstance();
    if (ci && client::gui::featureOn("Auto Sprint") && static_cast<Player*>(ci->getLocalPlayer()) == this) {
        if (auto input = getEntityContext().tryGetComponent<MoveInputComponent>()) {
            auto flag = static_cast<size_t>(MoveInputState::Flag::SprintDown);
            input->mRawInputState->mFlagValues->set(flag, true);
            input->mInputState->mFlagValues->set(flag, true);
        }
    }
    origin();
}
#pragma clang diagnostic pop
} // namespace

void registerAutoSprint() {
    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (AutoSprintHook::hook() == 0) {
        logger.info("Auto Sprint hook installed");
    } else {
        logger.warn("Auto Sprint: hook failed to install; Auto Sprint will not work");
    }
}
