#pragma once

#include <atomic>
#include <map>
#include <set>
#include <string>
#include <vector>

// Overdose - a utility client for Minecraft Bedrock Edition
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
std::map<std::string, std::vector<std::string>> hiveVotePreferencesSnapshot();
std::map<std::string, std::vector<std::string>> hiveAvoidPreferencesSnapshot();
} // namespace client::gui

namespace client::hiveutils {
void requeueNow();
void onNetworkHandlerCaptured();
} // namespace client::hiveutils

namespace client::net {
// Set from the exported resource-pack packet handler, which receives the
// client's network handler during every server login.
inline std::atomic<void*> clientNetworkHandler{nullptr};
} // namespace client::net

// Shared module settings
inline float freecamSpeed = 1.0f; // Freecam speed multiplier (blocks per second)
inline float elytraSpeed  = 1.0f; // Elytra Fly speed multiplier
inline float flySpeed     = 0.6f; // Fly speed in blocks per tick
inline float walkSpeed    = 1.5f; // Speed module multiplier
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

// Hive Utils settings (ported from BedrockTools)
inline bool hiveAutoRequeue = true;
inline int  hiveRequeueDelay = 0;
inline bool hiveUseHub = false;
inline bool hiveAutoRequeueSoloMode = false;
inline bool hiveAutoRequeueTeamElimination = true;
inline bool hiveAutoRequeueGameOver = true;
inline bool hiveRoleMurderer = false;
inline bool hiveRoleSheriff = false;
inline bool hiveRoleInnocent = false;
inline bool hiveRoleHider = false;
inline bool hiveRoleSeeker = false;
inline bool hiveRoleDeath = false;
inline bool hiveRoleRunner = false;
inline bool hiveDeathCountEnabled = false;
inline int  hiveDeathCountLimit = 5;
inline bool hiveCopyCustomServerCode = false;
inline bool hiveCopyCustomServerCodeCommand = false;
inline bool hiveHidePromoMessages = false;
inline bool hiveHideUnusedUnlocks = false;
inline bool hiveHidePlayerJoined = false;
inline bool hiveHideUnrankedPlayerMessages = false;
inline bool hiveHideHivePlusMessages = false;
inline bool hiveHideNoTeaming = false;
inline bool hiveShowConnectionMessages = false;
inline bool hiveAutoAcceptFriend = false;
inline bool hiveAutoAcceptParty = false;
inline bool hiveAutoMapVote = false;
inline bool hiveAnnounceVote = false;
inline std::string hiveAnnounceVoteMessage = "@here vote for {map}!";
inline bool hiveMapAvoider = false;
inline int  hiveRequeueKeybind = 0;
inline std::string hiveVoteGame = "bed";
inline std::string hiveVoteVariant = "REGULAR";
inline std::string hiveAvoidGame = "bed";
inline std::string hiveAvoidVariant = "REGULAR";
inline std::map<std::string, std::vector<std::string>> hiveVotePreferences;
inline std::map<std::string, std::vector<std::string>> hiveAvoidPreferences;
inline std::string hiveMapsGame = "bed";

// Feature modules
void registerFreecam();
void registerAutoTool();
void registerContainerEsp();
void registerFullbright();
void registerKillAura();
void registerElytraFly();
void registerAutoSprint();
void registerFly();
void registerSpeed();
void registerHiveUtils();
void registerNoDisconnect();
void registerForceGlobalRp();
