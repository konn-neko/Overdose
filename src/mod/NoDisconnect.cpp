// No Disconnect adapted from BedrockTools (MIT License, Copyright (c) 2026
// RadiantByte) - https://github.com/QYCottage/BedrockTools
//
// BedrockTools hooks the Android app lifecycle so an active session keeps
// running in the background. On Windows the same goal is reached by skipping
// the pause and suspend callbacks while a local player is in a world. The
// callbacks are held until the matching resume/unpause arrives, so the game's
// lifecycle state stays balanced.
//
// The lifecycle methods are not exported by the LeviLamina import library, so
// the vtable slot is found with a small probe table (the same method Fullbright
// uses for getGamma) and the function behind that slot is hooked at runtime.
#include <array>
#include <atomic>
#include <cstddef>
#include <utility>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/deps/application/AppPlatform.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"

namespace {

std::atomic_bool sHeldSuspend{false};
std::atomic_bool sHeldPause{false};

using LifecycleFn = void (*)(void*);

LifecycleFn sSuspendOriginal = nullptr;
LifecycleFn sResumeOriginal    = nullptr;
LifecycleFn sPauseOriginal     = nullptr;
LifecycleFn sUnpauseOriginal   = nullptr;

bool sessionActive() {
    auto ci = ll::service::getClientInstance();
    return ci && ci->getLocalPlayer() != nullptr;
}

void suspendDetour(void* self) {
    if (client::gui::featureOn("No Disconnect") && sessionActive()) {
        sHeldSuspend.store(true);
        return;
    }
    if (sSuspendOriginal) sSuspendOriginal(self);
}

void resumeDetour(void* self) {
    if (sHeldSuspend.exchange(false)) return;
    if (sResumeOriginal) sResumeOriginal(self);
}

void pauseDetour(void* self) {
    if (client::gui::featureOn("No Disconnect") && sessionActive()) {
        sHeldPause.store(true);
        return;
    }
    if (sPauseOriginal) sPauseOriginal(self);
}

void unpauseDetour(void* self) {
    if (sHeldPause.exchange(false)) return;
    if (sUnpauseOriginal) sUnpauseOriginal(self);
}

// ---------------------------------------------------------------------------
// Vtable slot probe
// ---------------------------------------------------------------------------

int gProbeSlot = -1;

template <std::size_t I>
void probeLifecycle(void*) {
    gProbeSlot = static_cast<int>(I);
}

template <std::size_t... I>
std::array<void*, sizeof...(I)> makeProbeTable(std::index_sequence<I...>) {
    return {reinterpret_cast<void*>(&probeLifecycle<I>)...};
}

void** probeTable() {
    static auto table = makeProbeTable(std::make_index_sequence<1024>{});
    return table.data();
}

int suspendedSlot() {
    void**           fake   = probeTable();
    AppPlatform* volatile object = reinterpret_cast<AppPlatform*>(&fake);
    gProbeSlot = -1;
    object->_fireAppSuspended();
    return gProbeSlot;
}

int resumedSlot() {
    void**           fake   = probeTable();
    AppPlatform* volatile object = reinterpret_cast<AppPlatform*>(&fake);
    gProbeSlot = -1;
    object->_fireAppResumed();
    return gProbeSlot;
}

int pausedSlot() {
    void**           fake   = probeTable();
    AppPlatform* volatile object = reinterpret_cast<AppPlatform*>(&fake);
    gProbeSlot = -1;
    object->_fireAppPaused();
    return gProbeSlot;
}

int unpausedSlot() {
    void**           fake   = probeTable();
    AppPlatform* volatile object = reinterpret_cast<AppPlatform*>(&fake);
    gProbeSlot = -1;
    object->_fireAppUnpaused();
    return gProbeSlot;
}

bool hookLifecycleSlot(LifecycleFn* original, int slot, void* detour) {
    if (*original) return true;
    if (slot < 0) return false;
    auto platform = ll::service::getAppPlatform();
    if (!platform) return false;
    void** vtable = *reinterpret_cast<void***>(platform.as_ptr());
    if (!vtable) return false;
    void* target = vtable[slot];
    if (!target) return false;
    ll::memory::hook(
        target,
        detour,
        reinterpret_cast<void**>(original),
        ll::memory::HookPriority::Normal
    );
    return *original != nullptr;
}

bool sLoggedHookInstall = false;
bool sLoggedHookFailure = false;

void ensureLifecycleHooks() {
    if (sSuspendOriginal && sResumeOriginal && sPauseOriginal && sUnpauseOriginal) {
        if (!sLoggedHookInstall) {
            sLoggedHookInstall = true;
            overdose::Overdose::getInstance().getSelf().getLogger().info("No Disconnect lifecycle hooks installed");
        }
        return;
    }
    if (!ll::service::getAppPlatform()) return;
    bool failed = false;
    failed |= !hookLifecycleSlot(&sSuspendOriginal, suspendedSlot(), reinterpret_cast<void*>(&suspendDetour));
    failed |= !hookLifecycleSlot(&sResumeOriginal, resumedSlot(), reinterpret_cast<void*>(&resumeDetour));
    failed |= !hookLifecycleSlot(&sPauseOriginal, pausedSlot(), reinterpret_cast<void*>(&pauseDetour));
    failed |= !hookLifecycleSlot(&sUnpauseOriginal, unpausedSlot(), reinterpret_cast<void*>(&unpauseDetour));
    if (sSuspendOriginal && sResumeOriginal && sPauseOriginal && sUnpauseOriginal) {
        if (!sLoggedHookInstall) {
            sLoggedHookInstall = true;
            overdose::Overdose::getInstance().getSelf().getLogger().info("No Disconnect lifecycle hooks installed");
        }
    } else if (failed && !sLoggedHookFailure) {
        sLoggedHookFailure = true;
        overdose::Overdose::getInstance().getSelf().getLogger().warn(
            "No Disconnect: lifecycle hook setup failed; pause/suspend will not be held"
        );
    }
}

} // namespace

void registerNoDisconnect() {
    ensureLifecycleHooks();
    ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientLevelTickEvent>(
        [](ll::event::ClientLevelTickEvent&) { ensureLifecycleHooks(); }
    );
}
