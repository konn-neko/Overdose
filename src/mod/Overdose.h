#pragma once

#include "ll/api/mod/NativeMod.h"

namespace overdose {

class Overdose {
public:
    static Overdose& getInstance();
    Overdose() : mSelf(*ll::mod::NativeMod::current()) {}
    [[nodiscard]] ll::mod::NativeMod& getSelf() const { return mSelf; }
    bool load();
    bool enable();
    bool disable();

private:
    ll::mod::NativeMod& mSelf;
};

} // namespace overdose
