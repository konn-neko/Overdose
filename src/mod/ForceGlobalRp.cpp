// Force Global Resource Pack adapted from BedrockTools (MIT License,
// Copyright (c) 2026 RadiantByte) - https://github.com/QYCottage/BedrockTools
#include "ll/api/memory/Hook.h"
#include "mc/client/network/ClientNetworkHandler.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/network/packet/ResourcePackStackPacket.h"
#include "mc/network/packet/ResourcePackStackPacketPayload.h"
#include "mc/network/packet/ResourcePacksInfoPacket.h"
#include "mc/network/packet/ResourcePacksInfoPacketPayload.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"

namespace {

// LL_TYPE_INSTANCE_HOOK declares _AutoHookCount, used only by auto-register
// hooks. Manual hooks do not use it, so hide the unused-variable warning here.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
LL_TYPE_INSTANCE_HOOK(
    ForceGlobalRpInfoHook,
    ll::memory::HookPriority::Normal,
    ClientNetworkHandler,
    &ClientNetworkHandler::$handle,
    void,
    NetworkIdentifier const& source,
    ResourcePacksInfoPacket const& packet
) {
    // Remember the live handler so Hive Utils can install its runtime hooks
    // immediately.
    client::net::clientNetworkHandler.store(static_cast<ClientNetworkHandler*>(this));
    client::hiveutils::onNetworkHandlerCaptured();
    if (client::gui::featureOn("Force Global RP")) {
        auto& payload = const_cast<ResourcePacksInfoPacketPayload&>(
            static_cast<ResourcePacksInfoPacketPayload const&>(packet)
        );
        payload.mResourcePackRequired = false;
        payload.mForceDisableVibrantVisuals = false;
    }
    origin(source, packet);
}

LL_TYPE_INSTANCE_HOOK(
    ForceGlobalRpStackHook,
    ll::memory::HookPriority::Normal,
    ClientNetworkHandler,
    &ClientNetworkHandler::$handle,
    void,
    NetworkIdentifier const& source,
    ResourcePackStackPacket const& packet
) {
    client::net::clientNetworkHandler.store(static_cast<ClientNetworkHandler*>(this));
    client::hiveutils::onNetworkHandlerCaptured();
    if (client::gui::featureOn("Force Global RP")) {
        auto& payload = const_cast<ResourcePackStackPacketPayload&>(
            static_cast<ResourcePackStackPacketPayload const&>(packet)
        );
        payload.mTexturePackRequired = false;
    }
    origin(source, packet);
}
#pragma clang diagnostic pop

} // namespace

void registerForceGlobalRp() {
    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (ForceGlobalRpInfoHook::hook() == 0) {
        logger.info("Force Global RP: resource pack info hook installed");
    } else {
        logger.warn("Force Global RP: resource pack info hook failed to install");
    }
    if (ForceGlobalRpStackHook::hook() == 0) {
        logger.info("Force Global RP: resource pack stack hook installed");
    } else {
        logger.warn("Force Global RP: resource pack stack hook failed to install");
    }
}
