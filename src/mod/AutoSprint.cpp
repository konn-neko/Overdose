// Sprint input approach adapted from BedrockTools (MIT License, Copyright (c) 2026 RadiantByte)
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/ecs/gamerefs_entity/EntityContext.h"
#include "mc/entity/components/MoveInputComponent.h"
#include "mc/world/actor/player/Player.h"
#include "mod/ClickGui.h"

namespace {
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
} // namespace

void registerAutoSprint() { AutoSprintHook::hook(); }
