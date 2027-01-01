#include <array>
#include <string>
#include <utility>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"

namespace {
// Finds which virtual-table slot getGamma uses, by calling it on a stand-in table.
template <std::size_t I>
float probe(void*) {
    return static_cast<float>(I);
}
template <std::size_t... I>
std::array<void*, sizeof...(I)> makeTable(std::index_sequence<I...>) {
    return {reinterpret_cast<void*>(&probe<I>)...};
}
std::size_t gammaSlot() {
    static auto       table = makeTable(std::make_index_sequence<1024>{});
    void**            fake  = table.data();
    IOptionRegistry* volatile object = reinterpret_cast<IOptionRegistry*>(&fake);
    return static_cast<std::size_t>(object->getGamma());
}

float (*originalGamma)(void*) = nullptr;
float brightGamma(void* self) {
    if (client::gui::featureOn("Fullbright")) return 1000.0f;
    return originalGamma ? originalGamma(self) : 0.0f;
}
} // namespace

void registerFullbright() {
    ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientLevelTickEvent>(
        [](ll::event::ClientLevelTickEvent&) {
            static bool hooked = false;
            static bool loggedFailure = false;
            if (hooked) return;
            auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
            auto ci = ll::service::getClientInstance();
            if (!ci) return;
            IOptionRegistry& options = ci->getOptions();
            void*            target  = (*reinterpret_cast<void***>(&options))[gammaSlot()];
            int result = ll::memory::hook(
                target,
                reinterpret_cast<void*>(&brightGamma),
                reinterpret_cast<void**>(&originalGamma),
                ll::memory::HookPriority::Normal
            );
            if (originalGamma) hooked = true; // try again next tick if the hook failed
            if (hooked) {
                logger.info("Fullbright: gamma hook installed");
            } else if (!loggedFailure) {
                loggedFailure = true;
                logger.warn(
                    "Fullbright: gamma hook failed to install (result " + std::to_string(result)
                    + "); retrying every tick"
                );
            }
        }
    );
}
