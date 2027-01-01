#pragma once

#include <set>
#include <string>

// Overdose - a single-player utility client for Minecraft Bedrock Edition
// (LeviLamina 26.60.14 / Minecraft 1.26.60).
//
// The menu API that the feature modules use lives in client::gui.
// The shared settings below are loaded from and saved to
// "<mods>/Overdose-settings.txt".

namespace client::gui {
void registerClickGui();
bool featureOn(std::string const& name);
bool menuShowing();
bool onHudScreen();
} // namespace client::gui

// Shared module settings
inline float freecamSpeed = 1.0f; // Freecam speed multiplier (blocks per second)
inline float elytraSpeed  = 1.0f; // Elytra Fly speed multiplier
inline float espFill      = 0.18f;
inline float espLine      = 0.65f;

// Container ESP whitelist. Keys are block names without the "minecraft:" prefix.
inline std::set<std::string> espWhitelist;
inline std::string espKey(std::string const& full) {
    std::string n = full.substr(full.find(':') + 1);
    if (n.ends_with("copper_chest")) return "copper_chest";
    if (n.ends_with("shulker_box")) return "shulker_box";
    if (n.ends_with("campfire")) return "campfire";
    if (n.starts_with("lit_")) return n.substr(4);
    return n;
}

// Kill Aura settings
inline std::set<std::string> killAuraMobs;
inline float killAuraRange      = 4.5f;
inline int   killAuraMaxTargets = 2;
inline int   killAuraDelay      = 10; // ticks between attack bursts (20 ticks = 1 second)
inline bool  killAuraAutoSwitch   = true;
inline bool  killAuraIgnoreBabies = true;
inline bool  killAuraIgnoreNamed  = false;
inline bool  killAuraIgnoreTamed  = true;

// Feature modules
void registerFreecam();
void registerAutoTool();
void registerContainerEsp();
void registerFullbright();
void registerKillAura();
void registerElytraFly();
void registerAutoSprint();
