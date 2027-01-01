#include "mod/Overdose.h"

#include "ll/api/mod/RegisterHelper.h"
#include "mod/ClickGui.h"
#include "mod/PlayerUtils.h"

namespace overdose {

Overdose& Overdose::getInstance() {
    static Overdose instance;
    return instance;
}

bool Overdose::load() { return true; }

bool Overdose::enable() {
    client::inv::registerTestKey();
    client::gui::registerClickGui();
    getSelf().getLogger().info("Overdose enabled");
    return true;
}

bool Overdose::disable() { return true; }

} // namespace overdose

LL_REGISTER_MOD(overdose::Overdose, overdose::Overdose::getInstance());
