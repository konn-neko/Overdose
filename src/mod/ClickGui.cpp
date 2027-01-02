#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/input/KeyInputEvent.h"
#include "ll/api/event/input/MouseInputEvent.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/CaretMeasureData.h"
#include "mc/client/gui/Font.h"
#include "mc/client/gui/FontHandle.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/gui/TextAlignment.h"
#include "mc/client/gui/controls/VisualTree.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/input/RectangleArea.h"
#include "mod/ClickGui.h"
#include "mod/HiveMaps.h"
#include "mod/Overdose.h"

namespace client::gui {
namespace {

constexpr float H  = 12.0f;  // row height
constexpr float PW = 88.0f;  // column width
constexpr float SW = 140.0f; // search box width
constexpr float WW = 280.0f; // module window width

constexpr mce::Color purple(0.50f, 0.20f, 0.80f, 1.0f);
constexpr mce::Color purpleDark(0.30f, 0.12f, 0.50f, 1.0f);
constexpr mce::Color dark(0.08f, 0.08f, 0.10f, 0.92f);
constexpr mce::Color dark2(0.14f, 0.14f, 0.17f, 0.95f);
constexpr mce::Color white(1.0f, 1.0f, 1.0f, 1.0f);
constexpr mce::Color gray(0.65f, 0.65f, 0.70f, 1.0f);
constexpr mce::Color green(0.30f, 0.90f, 0.30f, 1.0f);
constexpr mce::Color red(1.0f, 0.20f, 0.20f, 1.0f);
constexpr mce::Color black(0.0f, 0.0f, 0.0f, 1.0f);

struct Feature {
    std::string name;
    bool        on   = false;
    int         bind = 0;
};

struct Panel {
    std::string          title;
    float                x;
    float                y;
    bool                 closed = false;
    std::vector<Feature> features;
};

std::vector<Panel> panels = {
    {"Player",    8.0f,  24.0f, false, {{"Auto Tool"}}},
    {"Movement", 100.0f, 24.0f, false, {{"Auto Sprint"}, {"Fly"}, {"Speed"}, {"Elytra Fly"}}},
    {"Render",   192.0f, 24.0f, false, {{"Container ESP"}, {"Freecam"}, {"Fullbright"}}},
    {"Combat",   284.0f, 24.0f, false, {{"Kill Aura"}}},
    {"Misc",     8.0f,  84.0f, false, {{"Hive Utils"}, {"Hive Maps"}, {"No Disconnect"}, {"Force Global RP"}}},
};

// Menu state
bool        menuOpen = false;
float       mouseX = 0.0f, mouseY = 0.0f;
float       screenW = 0.0f, screenH = 0.0f;
bool        leftDown = false;

int   dragPanel = -1;
float dragOffX = 0.0f, dragOffY = 0.0f;
bool  draggingSearch = false;
float searchOffX = 0.0f, searchOffY = 0.0f;

float       searchX = 160.0f, searchY = 8.0f;
std::string searchText;

Feature* selected    = nullptr;
bool     waitingBind = false;
bool     waitingRequeueBind = false;
int      picking     = 0; // 0 = module window, 1 = block picker, 2 = mob picker, 3 = vote map picker, 4 = avoid map picker
int      scroll      = 0;

float* sliderValue = nullptr;
int*   sliderInt   = nullptr;
float  sliderMin = 0.0f, sliderMax = 1.0f;
int    sliderMinInt = 0, sliderMaxInt = 1;

float WX = 0.0f, WY = 0.0f;

std::mutex hivePrefsMutex;

// ---------------------------------------------------------------------------
// Small string helpers
// ---------------------------------------------------------------------------

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trimText(std::string s) {
    auto first = std::find_if_not(s.begin(), s.end(), [](unsigned char c) { return std::isspace(c) != 0; });
    auto last  = std::find_if_not(s.rbegin(), s.rend(), [](unsigned char c) { return std::isspace(c) != 0; }).base();
    if (first >= last) return {};
    return std::string(first, last);
}

std::string stripNs(std::string s) {
    if (s.starts_with("minecraft:")) s = s.substr(10);
    return s;
}

std::string niceName(std::string s) {
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '_') s[i] = ' ';
        else if (i == 0 || s[i - 1] == ' ') s[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[i])));
    }
    return s;
}

std::string typeLabel(std::string s) {
    std::replace(s.begin(), s.end(), '_', ' ');
    if (s.ends_with("shulker box")) s.replace(s.size() - 11, 11, "shulker");
    return s;
}

std::string fmt2(float v) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%.2f", v);
    return buf;
}

std::string keyName(int k) {
    if (k == 0) return "none";
    if (k >= 112 && k <= 123) return "F" + std::to_string(k - 111);
    if ((k >= '0' && k <= '9') || (k >= 'A' && k <= 'Z')) return std::string(1, static_cast<char>(k));
    return "key " + std::to_string(k);
}

// ---------------------------------------------------------------------------
// Module lookup
// ---------------------------------------------------------------------------

Feature* findFeature(std::string const& name) {
    for (auto& p : panels)
        for (auto& f : p.features)
            if (f.name == name) return &f;
    return nullptr;
}

bool isOn(std::string const& name) {
    Feature* f = findFeature(name);
    return f && f->on;
}

// During play the game draws four ScreenView objects each frame: crosshair,
// HUD, debug and toast. Only the HUD view has a visual tree rooted at
// "hud_screen" (the root control name is "<namespace>.hud_screen").
bool isHudRootName(std::string_view name) {
    return name == "hud_screen" || name.ends_with(".hud_screen");
}

bool isHudView(ScreenView const& view) {
    auto const& tree = view.mVisualTree.get();
    if (!tree) return false;
    return isHudRootName(tree->mRootControlName.get());
}

// The screen stack name is "hud_screen" only while the HUD is the top screen,
// so chat, containers and menus make this false.
bool clientOnHud() {
    auto ci = ll::service::getClientInstance();
    if (!ci) return false;
    std::string name = ci->getScreenName();
    return name.starts_with("hud_screen") || isHudRootName(name);
}

bool matches(Feature const& f) {
    if (searchText.empty()) return true;
    return lower(f.name).find(lower(searchText)) != std::string::npos;
}

std::vector<Feature*> visibleFeatures(Panel& p) {
    std::vector<Feature*> out;
    bool                  searching = !searchText.empty();
    if (p.closed && !searching) return out;
    for (auto& f : p.features)
        if (matches(f)) out.push_back(&f);
    return out;
}

bool panelVisible(Panel& p) {
    if (searchText.empty()) return true;
    return !visibleFeatures(p).empty();
}

// ---------------------------------------------------------------------------
// Saving and loading settings
// ---------------------------------------------------------------------------

std::filesystem::path settingsFile() {
    // Kept in the mods folder itself, so replacing the Overdose folder does not erase it.
    return ll::mod::NativeMod::current()->getModDir().parent_path() / "Overdose-settings.txt";
}

nlohmann::json mapPrefsToJson(std::map<std::string, std::vector<std::string>> const& prefs) {
    auto out = nlohmann::json::object();
    for (auto const& [key, values] : prefs) out[key] = values;
    return out;
}

std::map<std::string, std::vector<std::string>> jsonToMapPrefs(nlohmann::json const& value) {
    std::map<std::string, std::vector<std::string>> out;
    if (!value.is_object()) return out;
    for (auto it = value.begin(); it != value.end(); ++it) {
        if (!it.value().is_array()) continue;
        std::string key = trimText(it.key());
        if (key.empty()) continue;
        std::vector<std::string> values;
        std::set<std::string>    seen;
        for (auto const& item : it.value()) {
            if (!item.is_string()) continue;
            std::string name = trimText(item.get<std::string>());
            if (name.empty()) continue;
            if (seen.insert(lower(name)).second) values.push_back(std::move(name));
        }
        if (!values.empty()) out[key] = std::move(values);
    }
    return out;
}

nlohmann::json hiveSettingsJson() {
    auto j = nlohmann::json::object();
    j["autoRequeue"]                     = hiveAutoRequeue;
    j["requeueDelaySeconds"]             = hiveRequeueDelay;
    j["useHub"]                          = hiveUseHub;
    j["autoRequeueSoloMode"]             = hiveAutoRequeueSoloMode;
    j["autoRequeueTeamElimination"]      = hiveAutoRequeueTeamElimination;
    j["autoRequeueGameOver"]             = hiveAutoRequeueGameOver;
    j["roleMurderer"]                    = hiveRoleMurderer;
    j["roleSheriff"]                     = hiveRoleSheriff;
    j["roleInnocent"]                    = hiveRoleInnocent;
    j["roleHider"]                       = hiveRoleHider;
    j["roleSeeker"]                      = hiveRoleSeeker;
    j["roleDeath"]                       = hiveRoleDeath;
    j["roleRunner"]                      = hiveRoleRunner;
    j["deathCountEnabled"]               = hiveDeathCountEnabled;
    j["deathCountLimit"]                 = hiveDeathCountLimit;
    j["copyCustomServerCode"]            = hiveCopyCustomServerCode;
    j["copyCustomServerCodeIncludeCommand"] = hiveCopyCustomServerCodeCommand;
    j["hidePromoMessages"]               = hiveHidePromoMessages;
    j["hideUnusedUnlocks"]               = hiveHideUnusedUnlocks;
    j["hidePlayerJoined"]                = hiveHidePlayerJoined;
    j["hideUnrankedPlayerMessages"]      = hiveHideUnrankedPlayerMessages;
    j["hideHivePlusMessages"]            = hiveHideHivePlusMessages;
    j["hideNoTeaming"]                   = hiveHideNoTeaming;
    j["showConnectionMessages"]          = hiveShowConnectionMessages;
    j["autoAcceptFriend"]                = hiveAutoAcceptFriend;
    j["autoAcceptParty"]                 = hiveAutoAcceptParty;
    j["autoMapVote"]                     = hiveAutoMapVote;
    j["announceVote"]                    = hiveAnnounceVote;
    j["announceVoteMessage"]             = hiveAnnounceVoteMessage;
    j["mapAvoider"]                      = hiveMapAvoider;
    j["requeueKeybind"]                  = hiveRequeueKeybind;
    j["uiMapVoteGame"]                   = hiveVoteGame;
    j["uiMapVoteVariant"]                = hiveVoteVariant;
    j["uiMapAvoidGame"]                  = hiveAvoidGame;
    j["uiMapAvoidVariant"]               = hiveAvoidVariant;
    j["uiMapsGame"]                      = hiveMapsGame;
    j["mapVotePreferences"]              = mapPrefsToJson(hiveVotePreferences);
    j["mapAvoidPreferences"]             = mapPrefsToJson(hiveAvoidPreferences);
    return j;
}

void loadHiveSettings(nlohmann::json const& j) {
    auto readBool = [&](char const* key, bool& value) {
        auto it = j.find(key);
        if (it != j.end() && it->is_boolean()) value = it->get<bool>();
    };
    auto readInt = [&](char const* key, int& value) {
        auto it = j.find(key);
        if (it != j.end() && it->is_number_integer()) value = it->get<int>();
    };
    auto readString = [&](char const* key, std::string& value) {
        auto it = j.find(key);
        if (it != j.end() && it->is_string()) value = it->get<std::string>();
    };
    readBool("useHub", hiveUseHub);
    readBool("autoRequeue", hiveAutoRequeue);
    readInt("requeueDelaySeconds", hiveRequeueDelay);
    hiveRequeueDelay = std::clamp(hiveRequeueDelay, 0, 10);
    readBool("autoRequeueSoloMode", hiveAutoRequeueSoloMode);
    readBool("autoRequeueTeamElimination", hiveAutoRequeueTeamElimination);
    readBool("autoRequeueGameOver", hiveAutoRequeueGameOver);
    readBool("roleMurderer", hiveRoleMurderer);
    readBool("roleSheriff", hiveRoleSheriff);
    readBool("roleInnocent", hiveRoleInnocent);
    readBool("roleHider", hiveRoleHider);
    readBool("roleSeeker", hiveRoleSeeker);
    readBool("roleDeath", hiveRoleDeath);
    readBool("roleRunner", hiveRoleRunner);
    readBool("deathCountEnabled", hiveDeathCountEnabled);
    readInt("deathCountLimit", hiveDeathCountLimit);
    hiveDeathCountLimit = std::clamp(hiveDeathCountLimit, 1, 100);
    readBool("copyCustomServerCode", hiveCopyCustomServerCode);
    readBool("copyCustomServerCodeIncludeCommand", hiveCopyCustomServerCodeCommand);
    readBool("hidePromoMessages", hiveHidePromoMessages);
    readBool("hideUnusedUnlocks", hiveHideUnusedUnlocks);
    readBool("hidePlayerJoined", hiveHidePlayerJoined);
    readBool("hideUnrankedPlayerMessages", hiveHideUnrankedPlayerMessages);
    readBool("hideHivePlusMessages", hiveHideHivePlusMessages);
    readBool("hideNoTeaming", hiveHideNoTeaming);
    readBool("showConnectionMessages", hiveShowConnectionMessages);
    readBool("autoAcceptFriend", hiveAutoAcceptFriend);
    readBool("autoAcceptParty", hiveAutoAcceptParty);
    readBool("autoMapVote", hiveAutoMapVote);
    readBool("announceVote", hiveAnnounceVote);
    readString("announceVoteMessage", hiveAnnounceVoteMessage);
    readBool("mapAvoider", hiveMapAvoider);
    readInt("requeueKeybind", hiveRequeueKeybind);
    readString("uiMapVoteGame", hiveVoteGame);
    readString("uiMapVoteVariant", hiveVoteVariant);
    readString("uiMapAvoidGame", hiveAvoidGame);
    readString("uiMapAvoidVariant", hiveAvoidVariant);
    readString("uiMapsGame", hiveMapsGame);
    hiveVoteGame  = client::hive::apiGameId(hiveVoteGame);
    hiveAvoidGame = client::hive::apiGameId(hiveAvoidGame);
    hiveMapsGame  = client::hive::apiGameId(hiveMapsGame);
    if (hiveVoteGame.empty()) hiveVoteGame = "bed";
    if (hiveAvoidGame.empty()) hiveAvoidGame = "bed";
    if (hiveMapsGame.empty()) hiveMapsGame = "bed";
    hiveVoteVariant  = client::hive::normalizeVariant(hiveVoteVariant);
    hiveAvoidVariant = client::hive::normalizeVariant(hiveAvoidVariant);
    if (auto it = j.find("mapVotePreferences"); it != j.end()) {
        auto parsed = jsonToMapPrefs(*it);
        std::lock_guard lock(hivePrefsMutex);
        hiveVotePreferences = std::move(parsed);
    }
    if (auto it = j.find("mapAvoidPreferences"); it != j.end()) {
        auto parsed = jsonToMapPrefs(*it);
        std::lock_guard lock(hivePrefsMutex);
        hiveAvoidPreferences = std::move(parsed);
    }
}

std::string settingsText() {
    std::ostringstream out;
    out << "fill " << espFill << "\nline " << espLine << "\nspeed " << freecamSpeed << "\n";
    out << "elytra " << elytraSpeed << "\n";
    out << "fly " << flySpeed << "\nwalk " << walkSpeed << "\n";
    out << "kaRange " << killAuraRange << "\nkaDelay " << killAuraDelay << "\nkaMax " << killAuraMaxTargets << "\n";
    out << "kaSwitch " << killAuraAutoSwitch << "\nkaBabies " << killAuraIgnoreBabies << "\nkaNamed "
        << killAuraIgnoreNamed << "\nkaTamed " << killAuraIgnoreTamed << "\n";
    out << "search " << searchX << " " << searchY << "\n";
    for (auto& type : espWhitelist) out << "esp " << type << "\n";
    out << "mobs\n";
    for (auto& mob : killAuraMobs) out << "mob " << mob << "\n";
    out << "mobsreset\n";
    for (auto& p : panels) {
        out << "panel " << p.x << " " << p.y << " " << (p.closed ? 1 : 0) << " " << p.title << "\n";
        for (auto& f : p.features)
            if (f.bind) out << "bind " << f.bind << " " << f.name << "\n";
    }
    out << "hivecfg " << hiveSettingsJson().dump() << "\n";
    return out.str();
}

std::string lastSaved;

void saveIfChanged() {
    std::string now = settingsText();
    if (now == lastSaved) return;
    std::ofstream file(settingsFile());
    if (file << now) lastSaved = now;
}

void loadSettings() {
    std::ifstream file(settingsFile());
    if (!file) return;
    espWhitelist.clear();
    killAuraMobs.clear();
    {
        std::lock_guard lock(hivePrefsMutex);
        hiveVotePreferences.clear();
        hiveAvoidPreferences.clear();
    }
    std::string row;
    while (std::getline(file, row)) {
        std::istringstream in(row);
        std::string        kind;
        in >> kind;
        if (kind.empty()) continue;
        if (kind == "fill") in >> espFill;
        else if (kind == "line") in >> espLine;
        else if (kind == "speed") in >> freecamSpeed;
        else if (kind == "elytra") in >> elytraSpeed;
        else if (kind == "fly") in >> flySpeed;
        else if (kind == "walk") in >> walkSpeed;
        else if (kind == "kaRange") in >> killAuraRange;
        else if (kind == "kaDelay") in >> killAuraDelay;
        else if (kind == "kaMax") in >> killAuraMaxTargets;
        else if (kind == "kaSwitch") in >> killAuraAutoSwitch;
        else if (kind == "kaBabies") in >> killAuraIgnoreBabies;
        else if (kind == "kaNamed") in >> killAuraIgnoreNamed;
        else if (kind == "kaTamed") in >> killAuraIgnoreTamed;
        else if (kind == "search") in >> searchX >> searchY;
        else if (kind == "esp") {
            std::string name;
            if (in >> name) espWhitelist.insert(name);
        } else if (kind == "mob") {
            std::string name;
            if (in >> name) killAuraMobs.insert(name);
        } else if (kind == "mobsreset") {
            // End marker of the saved entity list.
        } else if (kind == "panel") {
            float       x, y;
            int         closed = 0;
            std::string name;
            if (!(in >> x >> y >> closed >> name)) continue;
            for (auto& p : panels)
                if (p.title == name) p.x = x, p.y = y, p.closed = closed != 0;
        } else if (kind == "bind") {
            int         key;
            std::string name;
            if (!(in >> key) || !std::getline(in >> std::ws, name)) continue;
            if (Feature* f = findFeature(name)) f->bind = key;
        } else if (kind == "hivecfg") {
            std::string rest;
            if (std::getline(in >> std::ws, rest)) {
                auto parsed = nlohmann::json::parse(rest, nullptr, false);
                if (!parsed.is_discarded() && parsed.is_object()) loadHiveSettings(parsed);
            }
        }
    }
    lastSaved = settingsText();
}

// ---------------------------------------------------------------------------
// Layout and small state helpers
// ---------------------------------------------------------------------------

void windowLayout() {
    WX = (screenW - WW) * 0.5f;
    WY = std::max(24.0f, (screenH - 340.0f) * 0.5f);
}

int moduleMaxRows() {
    windowLayout();
    return std::max(3, static_cast<int>((screenH - WY - H - 8.0f) / H) - 1);
}

void applySlider(float mx) {
    float t = std::clamp((mx - (WX + 6.0f)) / (WW - 12.0f), 0.0f, 1.0f);
    if (sliderValue) *sliderValue = sliderMin + t * (sliderMax - sliderMin);
    else if (sliderInt) *sliderInt = sliderMinInt + static_cast<int>(std::lround(t * float(sliderMaxInt - sliderMinInt)));
}

void typeChar(int key) {
    if (key == 0x08) {
        if (!searchText.empty()) searchText.pop_back();
        return;
    }
    bool ok = (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') || key == ' ' || key == '-';
    if (ok && searchText.size() < 24) searchText.push_back(static_cast<char>(key));
}

void closeMenu() {
    saveIfChanged();
    menuOpen       = false;
    selected       = nullptr;
    picking        = 0;
    scroll         = 0;
    waitingBind    = false;
    waitingRequeueBind = false;
    dragPanel      = -1;
    draggingSearch = false;
    leftDown       = false;
    sliderValue    = nullptr;
    sliderInt      = nullptr;
    searchText.clear();
}

// ---------------------------------------------------------------------------
// Module window rows and pickers
// ---------------------------------------------------------------------------

enum class Kind {
    Divider,
    Slider,
    IntSlider,
    Checkbox,
    Button,
    Bind,
    Search,
    AllNone,
    Block,
    Category,
    Mob,
    MapRow,
    RequeueBind,
    Back,
};

struct Row {
    Kind        kind = Kind::Divider;
    std::string text;
    std::string key;
    float*      value    = nullptr;
    float       min      = 0.0f;
    float       max      = 0.0f;
    int*        intValue = nullptr;
    int         minInt   = 0;
    int         maxInt   = 0;
    bool*       flag     = nullptr;
};

Row dividerRow(std::string text) {
    Row r;
    r.kind = Kind::Divider;
    r.text = std::move(text);
    return r;
}
Row sliderRow(std::string text, float* value, float min, float max) {
    Row r;
    r.kind  = Kind::Slider;
    r.text  = std::move(text);
    r.value = value;
    r.min   = min;
    r.max   = max;
    return r;
}
Row intSliderRow(std::string text, int* value, int min, int max) {
    Row r;
    r.kind     = Kind::IntSlider;
    r.text     = std::move(text);
    r.intValue = value;
    r.minInt   = min;
    r.maxInt   = max;
    return r;
}
Row checkRow(std::string text, bool* flag) {
    Row r;
    r.kind = Kind::Checkbox;
    r.text = std::move(text);
    r.flag = flag;
    return r;
}
Row buttonRow(std::string text) {
    Row r;
    r.kind = Kind::Button;
    r.text = std::move(text);
    return r;
}
Row bindRow() {
    Row r;
    r.kind = Kind::Bind;
    return r;
}
Row searchRow() {
    Row r;
    r.kind = Kind::Search;
    return r;
}
Row allNoneRow() {
    Row r;
    r.kind = Kind::AllNone;
    return r;
}
Row blockRow(std::string key) {
    Row r;
    r.kind = Kind::Block;
    r.key = r.text = std::move(key);
    return r;
}
Row mobRow(std::string key) {
    Row r;
    r.kind = Kind::Mob;
    r.key = r.text = std::move(key);
    return r;
}
Row mapRow(std::string key) {
    Row r;
    r.kind = Kind::MapRow;
    r.key = r.text = std::move(key);
    return r;
}
Row requeueBindRow() {
    Row r;
    r.kind = Kind::RequeueBind;
    return r;
}
Row categoryRow(std::string title) {
    Row r;
    r.kind = Kind::Category;
    r.key = r.text = std::move(title);
    return r;
}
Row backRow() {
    Row r;
    r.kind = Kind::Back;
    return r;
}

std::vector<std::string> const types = {
    "barrel",      "blast_furnace", "brewing_stand", "campfire",  "chest",  "chiseled_bookshelf",
    "copper_chest", "crafter",       "dispenser",     "decorated_pot", "dropper", "ender_chest",
    "furnace",     "hopper",         "shulker_box",   "smoker",    "trapped_chest"};

std::vector<std::string> shownTypes() {
    std::vector<std::string> out;
    std::string              q = lower(searchText);
    for (auto& t : types)
        if (q.empty() || lower(typeLabel(t)).find(q) != std::string::npos) out.push_back(t);
    return out;
}

struct MobGroup {
    std::string              title;
    std::vector<std::string> mobs;
};

std::vector<MobGroup> const mobGroups = {
    {"Hostile",
     {"minecraft:zombie", "minecraft:husk", "minecraft:drowned", "minecraft:skeleton", "minecraft:stray",
      "minecraft:bogged", "minecraft:creeper", "minecraft:spider", "minecraft:cave_spider", "minecraft:witch",
      "minecraft:slime", "minecraft:magma_cube", "minecraft:blaze", "minecraft:ghast", "minecraft:phantom",
      "minecraft:silverfish", "minecraft:endermite", "minecraft:guardian", "minecraft:shulker", "minecraft:pillager",
      "minecraft:vindicator", "minecraft:evocation_illager", "minecraft:ravager", "minecraft:vex",
      "minecraft:wither_skeleton", "minecraft:piglin_brute", "minecraft:breeze", "minecraft:creaking"}},
    {"Neutral",
     {"minecraft:enderman", "minecraft:piglin", "minecraft:zombified_piglin", "minecraft:hoglin", "minecraft:zoglin",
      "minecraft:bee", "minecraft:wolf", "minecraft:iron_golem", "minecraft:polar_bear", "minecraft:llama",
      "minecraft:trader_llama", "minecraft:panda", "minecraft:goat", "minecraft:dolphin"}},
    {"Passive",
     {"minecraft:cow", "minecraft:mooshroom", "minecraft:pig", "minecraft:sheep", "minecraft:chicken",
      "minecraft:rabbit", "minecraft:horse", "minecraft:donkey", "minecraft:mule", "minecraft:cat", "minecraft:ocelot",
      "minecraft:fox", "minecraft:parrot", "minecraft:bat", "minecraft:squid", "minecraft:glow_squid",
      "minecraft:cod", "minecraft:salmon", "minecraft:tropical_fish", "minecraft:pufferfish", "minecraft:turtle",
      "minecraft:axolotl", "minecraft:frog", "minecraft:tadpole", "minecraft:camel", "minecraft:sniffer",
      "minecraft:armadillo", "minecraft:allay", "minecraft:villager", "minecraft:wandering_trader",
      "minecraft:snow_golem", "minecraft:strider"}},
    {"Boss", {"minecraft:wither", "minecraft:ender_dragon", "minecraft:warden", "minecraft:elder_guardian"}},
};

std::vector<Row> mobRows() {
    std::vector<Row> out;
    std::string      q = lower(searchText);
    for (auto& group : mobGroups) {
        std::vector<std::string> hits;
        for (auto& id : group.mobs)
            if (q.empty() || lower(niceName(stripNs(id))).find(q) != std::string::npos) hits.push_back(id);
        if (hits.empty()) continue;
        out.push_back(categoryRow(group.title));
        for (auto& id : hits) out.push_back(mobRow(id));
    }
    return out;
}

std::string gameLabel(std::string const& id) {
    for (auto const& [gameId, label] : client::hive::gameOptions())
        if (gameId == id) return label;
    return id;
}

std::string nextGameId(std::string const& id) {
    auto const& options = client::hive::gameOptions();
    if (options.empty()) return "bed";
    for (std::size_t i = 0; i < options.size(); ++i)
        if (options[i].first == id) return options[(i + 1) % options.size()].first;
    return options.front().first;
}

std::vector<std::string> variantChoices(std::string const& game, std::string const& current) {
    std::vector<std::string> out;
    std::set<std::string>    seen;
    for (auto variant : client::hive::variantsForGame(game)) {
        variant = client::hive::normalizeVariant(std::move(variant));
        if (seen.insert(variant).second) out.push_back(std::move(variant));
    }
    std::string cur = client::hive::normalizeVariant(current);
    if (seen.insert(cur).second) out.push_back(cur);
    if (out.empty()) out.push_back("REGULAR");
    std::sort(out.begin(), out.end());
    return out;
}

std::string nextVariant(std::string const& game, std::string const& current) {
    auto options = variantChoices(game, current);
    if (options.empty()) return "REGULAR";
    std::string cur = client::hive::normalizeVariant(current);
    for (std::size_t i = 0; i < options.size(); ++i)
        if (options[i] == cur) return options[(i + 1) % options.size()];
    return options.front();
}

std::string mapRuleKeyFor(bool avoid) {
    return client::hive::mapRuleKey(
        avoid ? hiveAvoidGame : hiveVoteGame,
        avoid ? hiveAvoidVariant : hiveVoteVariant
    );
}

std::vector<std::string> selectedMaps(bool avoid) {
    auto const& prefs = avoid ? hiveAvoidPreferences : hiveVotePreferences;
    auto        it    = prefs.find(mapRuleKeyFor(avoid));
    if (it == prefs.end()) return {};
    return it->second;
}

bool isMapSelected(bool avoid, std::string const& name) {
    std::string wanted = lower(name);
    for (auto const& saved : selectedMaps(avoid))
        if (lower(saved) == wanted) return true;
    return false;
}

void toggleMap(bool avoid, std::string const& name) {
    std::lock_guard lock(hivePrefsMutex);
    std::string key = mapRuleKeyFor(avoid);
    auto&       prefs = avoid ? hiveAvoidPreferences : hiveVotePreferences;
    auto&       list  = prefs[key];
    std::string wanted = lower(name);
    auto        it = std::find_if(list.begin(), list.end(), [&](std::string const& item) { return lower(item) == wanted; });
    if (it != list.end()) list.erase(it);
    else list.push_back(name);
    if (list.empty()) prefs.erase(key);
}

std::vector<std::string> shownMapNames(bool avoid) {
    std::string game    = avoid ? hiveAvoidGame : hiveVoteGame;
    std::string variant = avoid ? hiveAvoidVariant : hiveVoteVariant;
    auto        saved   = selectedMaps(avoid);
    std::string query   = lower(searchText);
    std::vector<std::string> out;
    std::set<std::string>    seen;
    auto push = [&](std::string const& name) {
        if (!query.empty() && lower(name).find(query) == std::string::npos) return;
        if (!seen.insert(lower(name)).second) return;
        out.push_back(name);
    };
    for (auto const& map : client::hive::mapsForVariant(game, variant)) push(map.name);
    for (auto const& name : saved) push(name);
    return out;
}

std::string mapStatusShort(std::string const& game) {
    auto snapshot = client::hive::mapSnapshot(game);
    if (snapshot.loading) return snapshot.maps.empty() ? "Hive maps: loading..." : "Hive maps: refreshing...";
    if (!snapshot.maps.empty()) {
        if (!snapshot.error.empty() || snapshot.stale) {
            return "Hive maps: " + std::to_string(snapshot.maps.size()) + " cached";
        }
        return "Hive maps: " + std::to_string(snapshot.maps.size()) + " loaded";
    }
    if (!snapshot.error.empty()) return "Hive maps: no list";
    return "Hive maps: no data";
}

std::vector<Row> buildRows(Feature* f) {
    std::vector<Row> rows;
    windowLayout();
    if (!f) return rows;
    if (picking == 1) {
        auto list = shownTypes();
        int  room = std::max(4, static_cast<int>((screenH - WY - H - 8) / H) - 3);
        scroll    = std::clamp(scroll, 0, std::max(0, static_cast<int>(list.size()) - room));
        rows.push_back(searchRow());
        rows.push_back(allNoneRow());
        for (int i = scroll; i < scroll + room && i < static_cast<int>(list.size()); i++)
            rows.push_back(blockRow(list[i]));
        rows.push_back(backRow());
        return rows;
    }
    if (picking == 2) {
        auto list = mobRows();
        int  room = std::max(4, static_cast<int>((screenH - WY - H - 8) / H) - 3);
        scroll    = std::clamp(scroll, 0, std::max(0, static_cast<int>(list.size()) - room));
        rows.push_back(searchRow());
        rows.push_back(allNoneRow());
        for (int i = scroll; i < scroll + room && i < static_cast<int>(list.size()); i++)
            rows.push_back(list[i]);
        rows.push_back(backRow());
        return rows;
    }
    if (picking == 3 || picking == 4) {
        bool avoid = picking == 4;
        auto list  = shownMapNames(avoid);
        int  room  = std::max(4, static_cast<int>((screenH - WY - H - 8) / H) - 3);
        scroll     = std::clamp(scroll, 0, std::max(0, static_cast<int>(list.size()) - room));
        rows.push_back(searchRow());
        rows.push_back(allNoneRow());
        for (int i = scroll; i < scroll + room && i < static_cast<int>(list.size()); i++)
            rows.push_back(mapRow(list[i]));
        rows.push_back(backRow());
        return rows;
    }
    if (f->name == "Container ESP") {
        rows.push_back(sliderRow("Fill Opacity", &espFill, 0.0f, 1.0f));
        rows.push_back(sliderRow("Line Strength", &espLine, 0.0f, 1.0f));
        rows.push_back(buttonRow("Select Storage Blocks"));
    } else if (f->name == "Freecam") {
        rows.push_back(sliderRow("Speed", &freecamSpeed, 0.2f, 5.0f));
    } else if (f->name == "Fly") {
        rows.push_back(sliderRow("Speed", &flySpeed, 0.2f, 2.5f));
    } else if (f->name == "Speed") {
        rows.push_back(sliderRow("Multiplier", &walkSpeed, 1.0f, 5.0f));
    } else if (f->name == "Elytra Fly") {
        rows.push_back(sliderRow("Speed", &elytraSpeed, 0.2f, 2.5f));
    } else if (f->name == "Kill Aura") {
        rows.push_back(buttonRow("Select Entities"));
        rows.push_back(intSliderRow("Max Targets", &killAuraMaxTargets, 1, 8));
        rows.push_back(sliderRow("Range", &killAuraRange, 2.0f, 8.0f));
        rows.push_back(intSliderRow("Hit Delay", &killAuraDelay, 1, 40));
        rows.push_back(checkRow("Auto Switch", &killAuraAutoSwitch));
        rows.push_back(checkRow("Ignore Babies", &killAuraIgnoreBabies));
        rows.push_back(checkRow("Ignore Named", &killAuraIgnoreNamed));
        rows.push_back(checkRow("Ignore Tamed", &killAuraIgnoreTamed));
    } else if (f->name == "Hive Utils") {
        rows.push_back(dividerRow("Requeue"));
        rows.push_back(checkRow("Auto Requeue", &hiveAutoRequeue));
        rows.push_back(intSliderRow("Requeue Delay", &hiveRequeueDelay, 0, 10));
        rows.push_back(checkRow("Return To Hub", &hiveUseHub));
        rows.push_back(checkRow("Solo Death / Finish", &hiveAutoRequeueSoloMode));
        rows.push_back(checkRow("Team Eliminated", &hiveAutoRequeueTeamElimination));
        rows.push_back(checkRow("Game Over", &hiveAutoRequeueGameOver));
        rows.push_back(dividerRow("Shortcut"));
        rows.push_back(requeueBindRow());
        rows.push_back(buttonRow("Requeue Now"));
        rows.push_back(dividerRow("Roles: Murder Mystery"));
        rows.push_back(checkRow("Murderer", &hiveRoleMurderer));
        rows.push_back(checkRow("Sheriff", &hiveRoleSheriff));
        rows.push_back(checkRow("Innocent", &hiveRoleInnocent));
        rows.push_back(dividerRow("Roles: Hide and Seek"));
        rows.push_back(checkRow("Hider", &hiveRoleHider));
        rows.push_back(checkRow("Seeker", &hiveRoleSeeker));
        rows.push_back(dividerRow("Roles: DeathRun"));
        rows.push_back(checkRow("Death", &hiveRoleDeath));
        rows.push_back(checkRow("Runner", &hiveRoleRunner));
        rows.push_back(checkRow("Death Limit", &hiveDeathCountEnabled));
        rows.push_back(intSliderRow("Deaths Before Requeue", &hiveDeathCountLimit, 1, 100));
        rows.push_back(dividerRow("Maps: Auto Map Vote"));
        rows.push_back(checkRow("Auto Map Vote", &hiveAutoMapVote));
        rows.push_back(checkRow("Announce Vote", &hiveAnnounceVote));
        rows.push_back(checkRow("Map Avoider", &hiveMapAvoider));
        rows.push_back(buttonRow("Vote Game: " + gameLabel(hiveVoteGame)));
        rows.push_back(buttonRow("Vote Variant: " + client::hive::variantLabel(hiveVoteVariant)));
        rows.push_back(buttonRow("Select Preferred Maps"));
        rows.push_back(buttonRow("Avoid Game: " + gameLabel(hiveAvoidGame)));
        rows.push_back(buttonRow("Avoid Variant: " + client::hive::variantLabel(hiveAvoidVariant)));
        rows.push_back(buttonRow("Select Avoided Maps"));
        rows.push_back(dividerRow(mapStatusShort(hiveVoteGame)));
        rows.push_back(dividerRow(mapStatusShort(hiveAvoidGame)));
        rows.push_back(buttonRow("Refresh Hive Maps"));
        rows.push_back(buttonRow("Clear Hive Map Cache"));
        rows.push_back(dividerRow("Chat Filters"));
        rows.push_back(checkRow("Promo Messages", &hiveHidePromoMessages));
        rows.push_back(checkRow("Unused Unlocks", &hiveHideUnusedUnlocks));
        rows.push_back(checkRow("Player Joined", &hiveHidePlayerJoined));
        rows.push_back(checkRow("Unranked Chat", &hiveHideUnrankedPlayerMessages));
        rows.push_back(checkRow("Hive Plus Chat", &hiveHideHivePlusMessages));
        rows.push_back(checkRow("No Teaming", &hiveHideNoTeaming));
        rows.push_back(checkRow("Show Connection Msgs", &hiveShowConnectionMessages));
        rows.push_back(dividerRow("Social"));
        rows.push_back(checkRow("Auto Accept Friends", &hiveAutoAcceptFriend));
        rows.push_back(checkRow("Auto Accept Party", &hiveAutoAcceptParty));
        rows.push_back(dividerRow("Custom Server"));
        rows.push_back(checkRow("Copy Join Code", &hiveCopyCustomServerCode));
        rows.push_back(checkRow("Include /cs Command", &hiveCopyCustomServerCodeCommand));
    } else if (f->name == "Hive Maps") {
        rows.push_back(dividerRow("Hive Map Data"));
        rows.push_back(buttonRow("Game: " + gameLabel(hiveMapsGame)));
        rows.push_back(dividerRow(mapStatusShort(hiveMapsGame)));
        auto variants = client::hive::variantsForGame(hiveMapsGame);
        rows.push_back(dividerRow("Variants: " + std::to_string(variants.size())));
        rows.push_back(buttonRow("Refresh Maps"));
        rows.push_back(buttonRow("Clear Hive Map Cache"));
    }
    rows.push_back(dividerRow("Bind"));
    rows.push_back(bindRow());
    rows.push_back(dividerRow("Active"));
    rows.push_back(checkRow("Enabled", &f->on));
    int maxRows = moduleMaxRows();
    scroll      = std::clamp(scroll, 0, std::max(0, static_cast<int>(rows.size()) - maxRows));
    return rows;
}

// ---------------------------------------------------------------------------
// Click handling
// ---------------------------------------------------------------------------

void mainClick(float mx, float my, bool right) {
    if (mx >= searchX && mx < searchX + SW && my >= searchY && my < searchY + H) {
        if (!right) {
            draggingSearch = true;
            searchOffX     = mx - searchX;
            searchOffY     = my - searchY;
        }
        return;
    }
    for (auto& p : panels) {
        if (!panelVisible(p)) continue;
        if (mx >= p.x && mx < p.x + PW && my >= p.y && my < p.y + H) {
            if (right) {
                p.closed = !p.closed;
            } else {
                dragPanel = static_cast<int>(&p - panels.data());
                dragOffX  = mx - p.x;
                dragOffY  = my - p.y;
            }
            return;
        }
        if (p.closed && searchText.empty()) continue;
        float y = p.y + H;
        for (auto& f : p.features) {
            if (!matches(f)) continue;
            if (mx >= p.x && mx < p.x + PW && my >= y && my < y + H) {
                if (right) {
                    selected           = &f;
                    picking            = 0;
                    scroll             = 0;
                    searchText.clear();
                    waitingBind        = false;
                    waitingRequeueBind = false;
                    if (f.name == "Hive Utils") {
                        client::hive::refreshMapsAsync(hiveVoteGame, false);
                        client::hive::refreshMapsAsync(hiveAvoidGame, false);
                    } else if (f.name == "Hive Maps") {
                        client::hive::refreshMapsAsync(hiveMapsGame, false);
                    }
                } else {
                    f.on = !f.on;
                    if (f.on && f.name == "Hive Utils") {
                        client::hive::refreshMapsAsync(hiveVoteGame, false);
                        client::hive::refreshMapsAsync(hiveAvoidGame, false);
                    } else if (f.on && f.name == "Hive Maps") {
                        client::hive::refreshMapsAsync(hiveMapsGame, false);
                    }
                }
                return;
            }
            y += H;
        }
    }
}

void moduleClick(float mx, float my) {
    if (!selected) return;
    windowLayout();
    if (mx < WX || mx >= WX + WW || my < WY) return;
    if (my < WY + H) {
        if (mx >= WX + WW - 22.0f) { // close button
            selected           = nullptr;
            picking            = 0;
            scroll             = 0;
            searchText.clear();
            waitingBind        = false;
            waitingRequeueBind = false;
        }
        return;
    }
    auto rows = buildRows(selected);
    int  idx  = static_cast<int>((my - (WY + H)) / H);
    if (picking == 0) {
        int maxRows = moduleMaxRows();
        int first   = std::clamp(scroll, 0, std::max(0, static_cast<int>(rows.size()) - maxRows));
        if (idx >= maxRows) return;
        idx += first;
    }
    if (idx < 0 || idx >= static_cast<int>(rows.size())) return;
    Row const& r = rows[idx];
    switch (r.kind) {
    case Kind::Slider:
        if (r.value) {
            sliderValue = r.value;
            sliderInt   = nullptr;
            sliderMin   = r.min;
            sliderMax   = r.max;
            applySlider(mx);
        }
        break;
    case Kind::IntSlider:
        if (r.intValue) {
            sliderInt    = r.intValue;
            sliderValue  = nullptr;
            sliderMinInt = r.minInt;
            sliderMaxInt = r.maxInt;
            applySlider(mx);
        }
        break;
    case Kind::Checkbox:
        if (r.flag) *r.flag = !*r.flag;
        break;
    case Kind::Bind:
        waitingBind = true;
        break;
    case Kind::RequeueBind:
        waitingRequeueBind = true;
        break;
    case Kind::Button:
        if (r.text == "Select Storage Blocks") {
            picking = 1;
            scroll  = 0;
            searchText.clear();
        } else if (r.text == "Select Entities") {
            picking = 2;
            scroll  = 0;
            searchText.clear();
        } else if (r.text == "Select Preferred Maps") {
            picking = 3;
            scroll  = 0;
            searchText.clear();
        } else if (r.text == "Select Avoided Maps") {
            picking = 4;
            scroll  = 0;
            searchText.clear();
        } else if (r.text == "Requeue Now") {
            client::hiveutils::requeueNow();
        } else if (r.text == "Refresh Hive Maps") {
            client::hive::refreshMapsAsync(hiveVoteGame, true);
            client::hive::refreshMapsAsync(hiveAvoidGame, true);
        } else if (r.text == "Refresh Maps") {
            client::hive::refreshMapsAsync(hiveMapsGame, true);
        } else if (r.text == "Clear Hive Map Cache") {
            client::hive::clearMapCache();
            client::hive::refreshMapsAsync(hiveVoteGame, true);
            client::hive::refreshMapsAsync(hiveAvoidGame, true);
            client::hive::refreshMapsAsync(hiveMapsGame, true);
        } else if (r.text.starts_with("Vote Game: ")) {
            hiveVoteGame    = nextGameId(hiveVoteGame);
            hiveVoteVariant = "REGULAR";
            client::hive::refreshMapsAsync(hiveVoteGame, false);
        } else if (r.text.starts_with("Vote Variant: ")) {
            hiveVoteVariant = nextVariant(hiveVoteGame, hiveVoteVariant);
        } else if (r.text.starts_with("Avoid Game: ")) {
            hiveAvoidGame    = nextGameId(hiveAvoidGame);
            hiveAvoidVariant = "REGULAR";
            client::hive::refreshMapsAsync(hiveAvoidGame, false);
        } else if (r.text.starts_with("Avoid Variant: ")) {
            hiveAvoidVariant = nextVariant(hiveAvoidGame, hiveAvoidVariant);
        } else if (r.text.starts_with("Game: ")) {
            hiveMapsGame = nextGameId(hiveMapsGame);
            client::hive::refreshMapsAsync(hiveMapsGame, false);
        }
        break;
    case Kind::AllNone:
        if (picking == 1) {
            if (mx < WX + WW * 0.5f) espWhitelist.insert(types.begin(), types.end());
            else espWhitelist.clear();
        } else if (picking == 2) {
            if (mx < WX + WW * 0.5f) {
                for (auto& g : mobGroups)
                    for (auto& id : g.mobs) killAuraMobs.insert(id);
            } else {
                killAuraMobs.clear();
            }
        } else if (picking == 3 || picking == 4) {
            bool avoid = picking == 4;
            std::string key = mapRuleKeyFor(avoid);
            std::lock_guard lock(hivePrefsMutex);
            if (mx < WX + WW * 0.5f) {
                std::string game    = avoid ? hiveAvoidGame : hiveVoteGame;
                std::string variant = avoid ? hiveAvoidVariant : hiveVoteVariant;
                auto&       prefs   = avoid ? hiveAvoidPreferences : hiveVotePreferences;
                auto&       list    = prefs[key];
                for (auto const& map : client::hive::mapsForVariant(game, variant)) {
                    bool exists = false;
                    for (auto const& saved : list)
                        if (lower(saved) == lower(map.name)) exists = true;
                    if (!exists) list.push_back(map.name);
                }
            } else {
                if (avoid) hiveAvoidPreferences.erase(key);
                else hiveVotePreferences.erase(key);
            }
        }
        break;
    case Kind::Block:
        if (!espWhitelist.erase(r.key)) espWhitelist.insert(r.key);
        break;
    case Kind::Mob:
        if (!killAuraMobs.erase(r.key)) killAuraMobs.insert(r.key);
        break;
    case Kind::MapRow:
        toggleMap(picking == 4, r.key);
        break;
    case Kind::Category: {
        bool all = true;
        for (auto& g : mobGroups)
            if (g.title == r.key)
                for (auto& id : g.mobs)
                    if (!killAuraMobs.count(id)) all = false;
        for (auto& g : mobGroups)
            if (g.title == r.key)
                for (auto& id : g.mobs) {
                    if (all) killAuraMobs.erase(id);
                    else killAuraMobs.insert(id);
                }
        break;
    }
    case Kind::Back:
        picking            = 0;
        scroll             = 0;
        searchText.clear();
        waitingRequeueBind = false;
        break;
    case Kind::Search:
    case Kind::Divider:
        break;
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

void bar(MinecraftUIRenderContext& ctx, float x, float y, float w, float h, mce::Color color, float alpha = 1.0f) {
    if (w <= 0.0f || h <= 0.0f) return;
    RectangleArea r;
    r._x0 = x;
    r._x1 = x + w;
    r._y0 = y;
    r._y1 = y + h;
    ctx.fillRectangle(r, color, alpha);
}

void text(
    MinecraftUIRenderContext& ctx,
    Font&                     font,
    float                     x,
    float                     y,
    float                     w,
    std::string const&        str,
    mce::Color                color,
    ui::TextAlignment         align = ui::TextAlignment::Left
) {
    RectangleArea rect;
    rect._x0 = x;
    rect._x1 = x + w;
    rect._y0 = y;
    rect._y1 = y + H;
    TextMeasureData measure{1.0f, 0.0f, false, false, false, align};
    CaretMeasureData caret{0, false};
    ctx.drawText(font, rect, std::string(str), color, 1.0f, align, measure, caret);
}

void plusMinus(MinecraftUIRenderContext& ctx, float y, bool on) {
    bar(ctx, WX + WW - 24.0f, y + 1.0f, H - 2.0f, H - 2.0f, black);
    mce::Color sign = on ? red : green;
    bar(ctx, WX + WW - 21.0f, y + 5.5f, H - 8.0f, 2.0f, sign);
    if (!on) bar(ctx, WX + WW - 19.5f, y + 4.0f, 2.0f, H - 8.0f, sign);
}

void drawRow(MinecraftUIRenderContext& ctx, Font& font, Row const& r, float y) {
    switch (r.kind) {
    case Kind::Divider:
        bar(ctx, WX, y, WW, H, dark2);
        text(ctx, font, WX + 8.0f, y, WW - 16.0f, r.text, gray, ui::TextAlignment::Left);
        break;
    case Kind::Slider: {
        bar(ctx, WX, y, WW, H, dark);
        float t = (r.value && r.max > r.min) ? std::clamp((*r.value - r.min) / (r.max - r.min), 0.0f, 1.0f) : 0.0f;
        if (t > 0.0f) bar(ctx, WX, y, WW * t, H, purpleDark);
        text(ctx, font, WX, y, WW, r.text + ": " + fmt2(r.value ? *r.value : 0.0f), white, ui::TextAlignment::Center);
        break;
    }
    case Kind::IntSlider: {
        bar(ctx, WX, y, WW, H, dark);
        float t = (r.intValue && r.maxInt > r.minInt)
                    ? std::clamp(float(*r.intValue - r.minInt) / float(r.maxInt - r.minInt), 0.0f, 1.0f)
                    : 0.0f;
        if (t > 0.0f) bar(ctx, WX, y, WW * t, H, purpleDark);
        text(
            ctx, font, WX, y, WW, r.text + ": " + std::to_string(r.intValue ? *r.intValue : 0), white,
            ui::TextAlignment::Center
        );
        break;
    }
    case Kind::Checkbox:
        bar(ctx, WX, y, WW, H, dark);
        text(ctx, font, WX + 8.0f, y, WW - 34.0f, r.text, white, ui::TextAlignment::Left);
        bar(ctx, WX + WW - 20.0f, y + 2.0f, H - 4.0f, H - 4.0f, black);
        if (r.flag && *r.flag) bar(ctx, WX + WW - 18.0f, y + 4.0f, H - 8.0f, H - 8.0f, purple);
        break;
    case Kind::Button:
        bar(ctx, WX, y, WW, H, purpleDark);
        text(ctx, font, WX, y, WW, r.text, white, ui::TextAlignment::Center);
        break;
    case Kind::Bind:
        bar(ctx, WX, y, WW, H, dark);
        text(
            ctx, font, WX + 8.0f, y, WW - 16.0f,
            "Bind: " + (waitingBind ? std::string("press a key...") : keyName(selected ? selected->bind : 0)), white,
            ui::TextAlignment::Left
        );
        break;
    case Kind::Search:
        bar(ctx, WX, y, WW, H, dark2);
        text(ctx, font, WX + 8.0f, y, WW - 16.0f, "Search: " + searchText + "_", white, ui::TextAlignment::Left);
        break;
    case Kind::AllNone:
        bar(ctx, WX, y, WW * 0.5f, H, dark);
        bar(ctx, WX + WW * 0.5f, y, WW * 0.5f, H, dark);
        text(ctx, font, WX, y, WW * 0.5f, "[ All ]", white, ui::TextAlignment::Center);
        text(ctx, font, WX + WW * 0.5f, y, WW * 0.5f, "[ None ]", white, ui::TextAlignment::Center);
        break;
    case Kind::Block:
        bar(ctx, WX, y, WW, H, dark);
        text(ctx, font, WX + 10.0f, y, WW - 40.0f, niceName(r.key), white, ui::TextAlignment::Left);
        plusMinus(ctx, y, espWhitelist.count(r.key) > 0);
        break;
    case Kind::Mob:
        bar(ctx, WX, y, WW, H, dark);
        text(ctx, font, WX + 10.0f, y, WW - 34.0f, niceName(stripNs(r.key)), white, ui::TextAlignment::Left);
        bar(ctx, WX + WW - 20.0f, y + 2.0f, H - 4.0f, H - 4.0f, black);
        if (killAuraMobs.count(r.key) > 0) bar(ctx, WX + WW - 18.0f, y + 4.0f, H - 8.0f, H - 8.0f, purple);
        break;
    case Kind::MapRow:
        bar(ctx, WX, y, WW, H, dark);
        text(ctx, font, WX + 10.0f, y, WW - 34.0f, r.text, white, ui::TextAlignment::Left);
        bar(ctx, WX + WW - 20.0f, y + 2.0f, H - 4.0f, H - 4.0f, black);
        if (isMapSelected(picking == 4, r.key)) bar(ctx, WX + WW - 18.0f, y + 4.0f, H - 8.0f, H - 8.0f, purple);
        break;
    case Kind::RequeueBind:
        bar(ctx, WX, y, WW, H, dark);
        text(
            ctx, font, WX + 8.0f, y, WW - 16.0f,
            "Requeue Key: " + (waitingRequeueBind ? std::string("press a key...") : keyName(hiveRequeueKeybind)),
            white, ui::TextAlignment::Left
        );
        break;
    case Kind::Category: {
        bar(ctx, WX, y, WW, H, purpleDark);
        text(ctx, font, WX + 10.0f, y, WW - 40.0f, r.text, white, ui::TextAlignment::Left);
        bool all = true, any = false;
        for (auto& g : mobGroups)
            if (g.title == r.key)
                for (auto& id : g.mobs) {
                    bool on = killAuraMobs.count(id) > 0;
                    all     = all && on;
                    any     = any || on;
                }
        bar(ctx, WX + WW - 24.0f, y + 1.0f, H - 2.0f, H - 2.0f, black);
        if (all) bar(ctx, WX + WW - 21.0f, y + 4.0f, H - 8.0f, H - 8.0f, purple);
        else if (any) bar(ctx, WX + WW - 19.5f, y + 5.5f, H - 5.0f, 2.0f, gray);
        break;
    }
    case Kind::Back:
        bar(ctx, WX, y, WW, H, purpleDark);
        text(ctx, font, WX, y, WW, "[ Back ]", white, ui::TextAlignment::Center);
        break;
    }
}

void drawMain(MinecraftUIRenderContext& ctx, Font& font) {
    bool searching = !searchText.empty();
    for (auto& p : panels) {
        auto visible = visibleFeatures(p);
        if (searching && visible.empty()) continue;
        bar(ctx, p.x, p.y, PW, H, purple);
        text(ctx, font, p.x, p.y, PW - 12.0f, p.title, white, ui::TextAlignment::Center);
        text(ctx, font, p.x + PW - 11.0f, p.y, 8.0f, p.closed && !searching ? ">" : "v", white, ui::TextAlignment::Center);
        if (!searching && p.closed) continue;
        float y = p.y + H;
        for (auto* f : visible) {
            bar(ctx, p.x, y, PW, H, dark);
            if (f->on) bar(ctx, p.x, y, 2.0f, H, purple);
            text(ctx, font, p.x + 4.0f, y, PW - 8.0f, f->name, f->on ? white : gray, ui::TextAlignment::Center);
            y += H;
        }
    }
    bar(ctx, searchX, searchY, SW, H, purple);
    text(ctx, font, searchX + 4.0f, searchY, SW - 8.0f, "Search: " + searchText + "_", white, ui::TextAlignment::Left);
}

void drawModule(MinecraftUIRenderContext& ctx, Font& font) {
    windowLayout();
    auto   rows  = buildRows(selected);
    size_t first = 0;
    size_t count = rows.size();
    if (picking == 0) {
        int maxRows = moduleMaxRows();
        first = static_cast<size_t>(std::clamp(scroll, 0, std::max(0, static_cast<int>(rows.size()) - maxRows)));
        count = std::min(rows.size() - first, static_cast<size_t>(maxRows));
    }
    float total = (1.0f + static_cast<float>(count)) * H;
    bar(ctx, WX, WY, WW, total, mce::Color(0.07f, 0.07f, 0.09f, 0.95f));
    bar(ctx, WX, WY, WW, H, purple);
    text(ctx, font, WX, WY, WW - 20.0f, selected->name, white, ui::TextAlignment::Center);
    text(ctx, font, WX + WW - 20.0f, WY, 16.0f, "X", white, ui::TextAlignment::Center);
    for (size_t i = 0; i < count; i++)
        drawRow(ctx, font, rows[first + i], WY + (1.0f + static_cast<float>(i)) * H);
}

void drawGui(MinecraftUIRenderContext& ctx, Font& font) {
    bar(ctx, 0.0f, 0.0f, screenW, screenH, mce::Color(0.0f, 0.0f, 0.0f, 1.0f), 0.35f);
    if (selected) drawModule(ctx, font);
    else drawMain(ctx, font);
}

// The context keeps its default font handle; use it for all menu text.
Font* getFont(MinecraftUIRenderContext& ctx) { return ctx.mDebugTextFontHandle->mDefaultFont.get(); }

} // namespace

std::map<std::string, std::vector<std::string>> hiveVotePreferencesSnapshot() {
    std::lock_guard lock(hivePrefsMutex);
    return hiveVotePreferences;
}

std::map<std::string, std::vector<std::string>> hiveAvoidPreferencesSnapshot() {
    std::lock_guard lock(hivePrefsMutex);
    return hiveAvoidPreferences;
}

bool featureOn(std::string const& name) { return isOn(name); }

bool menuShowing() { return menuOpen; }

bool onHudScreen() { return clientOnHud(); }

void registerClickGui() {
    loadSettings();

    registerFreecam();
    registerAutoTool();
    registerContainerEsp();
    registerFullbright();
    registerKillAura();
    registerElytraFly();
    registerAutoSprint();
    registerFly();
    registerSpeed();
    registerHiveUtils();
    registerNoDisconnect();
    registerForceGlobalRp();

    auto& bus = ll::event::EventBus::getInstance();

    // Keyboard: Insert opens and closes the menu, Escape goes back, typing searches.
    bus.emplaceListener<ll::event::KeyInputEvent>([](ll::event::KeyInputEvent& ev) {
        int  key  = ev.keyCode();
        bool down = ev.isDown();

        if (down && key == 0x2D && !waitingBind && !waitingRequeueBind) { // Insert
            if (!menuOpen) {
                auto ci = ll::service::getClientInstance();
                if (!ci) return;
                if (!clientOnHud()) {
                    overdose::Overdose::getInstance().getSelf().getLogger().info(
                        "Overdose: Insert ignored; current screen is '{}'", ci->getScreenName()
                    );
                    return;
                }
                screenW = ci->getGuiData()->mScreenSizeData->clientUIScreenSize->x;
                screenH = ci->getGuiData()->mScreenSizeData->clientUIScreenSize->y;
                if (screenW <= 0.0f || screenH <= 0.0f) return;
                // Positions from the save file may be off-screen after a resolution change.
                for (auto& p : panels) {
                    p.x = std::clamp(p.x, 0.0f, std::max(0.0f, screenW - PW));
                    p.y = std::clamp(p.y, 0.0f, std::max(0.0f, screenH - H));
                }
                searchX = std::clamp(searchX, 0.0f, std::max(0.0f, screenW - SW));
                searchY = std::clamp(searchY, 0.0f, std::max(0.0f, screenH - H));
                mouseX     = screenW * 0.5f;
                mouseY     = screenH * 0.5f;
                leftDown   = false;
                menuOpen   = true;
                searchText.clear();
                overdose::Overdose::getInstance().getSelf().getLogger().info("Overdose: menu opened");
            } else {
                closeMenu();
            }
            ev.cancel();
            return;
        }

        if (!menuOpen) {
            if (down && clientOnHud()) {
                if (hiveRequeueKeybind && hiveRequeueKeybind == key) client::hiveutils::requeueNow();
                for (auto& p : panels)
                    for (auto& f : p.features)
                        if (f.bind && f.bind == key) f.on = !f.on;
            }
            return;
        }

        if (down) {
            if (waitingBind) {
                if (selected) selected->bind = (key == 0x1B || key == 0x08) ? 0 : key;
                waitingBind = false;
            } else if (waitingRequeueBind) {
                hiveRequeueKeybind = (key == 0x1B || key == 0x08) ? 0 : key;
                waitingRequeueBind = false;
            } else if (key == 0x1B) { // Escape
                if (picking != 0) {
                    picking = 0;
                    scroll  = 0;
                    searchText.clear();
                } else if (selected) {
                    selected           = nullptr;
                    waitingBind        = false;
                    waitingRequeueBind = false;
                } else {
                    closeMenu();
                }
            } else if (!selected || picking != 0) {
                typeChar(key);
            }
        }
        ev.cancel();
    });

    // Mouse: the menu takes the mouse movement to steer its own pointer and
    // cancels the events so the camera does not turn.
    bus.emplaceListener<ll::event::MouseInputEvent>([](ll::event::MouseInputEvent& ev) {
        if (!menuOpen) return;
        auto ci = ll::service::getClientInstance();
        if (!ci) return;
        screenW = ci->getGuiData()->mScreenSizeData->clientUIScreenSize->x;
        screenH = ci->getGuiData()->mScreenSizeData->clientUIScreenSize->y;
        float scaleX = ci->getGuiData()->mScreenSizeData->clientScreenSize->x > 0.0f
                         ? ci->getGuiData()->mScreenSizeData->clientUIScreenSize->x
                             / ci->getGuiData()->mScreenSizeData->clientScreenSize->x
                         : 1.0f;
        float scaleY = ci->getGuiData()->mScreenSizeData->clientScreenSize->y > 0.0f
                         ? ci->getGuiData()->mScreenSizeData->clientUIScreenSize->y
                             / ci->getGuiData()->mScreenSizeData->clientScreenSize->y
                         : 1.0f;

        int id   = static_cast<int>(ev.actionButtonId());
        int data = static_cast<int>(ev.buttonData());

        if (id == 0) { // mouse movement
            mouseX = std::clamp(mouseX + float(ev.dx()) * scaleX, 0.0f, screenW);
            mouseY = std::clamp(mouseY + float(ev.dy()) * scaleY, 0.0f, screenH);
            if (leftDown) {
                if (sliderValue || sliderInt) {
                    applySlider(mouseX);
                } else if (dragPanel >= 0 && dragPanel < static_cast<int>(panels.size())) {
                    auto& p = panels[dragPanel];
                    p.x     = std::clamp(mouseX - dragOffX, 0.0f, std::max(0.0f, screenW - PW));
                    p.y     = std::clamp(mouseY - dragOffY, 0.0f, std::max(0.0f, screenH - H));
                } else if (draggingSearch) {
                    searchX = std::clamp(mouseX - searchOffX, 0.0f, std::max(0.0f, screenW - SW));
                    searchY = std::clamp(mouseY - searchOffY, 0.0f, std::max(0.0f, screenH - H));
                }
            }
            ev.cancel();
            return;
        }
        if (id == 1) { // left button
            if (data == 1) {
                leftDown = true;
                if (selected) moduleClick(mouseX, mouseY);
                else mainClick(mouseX, mouseY, false);
            } else if (data == 0) {
                leftDown       = false;
                dragPanel      = -1;
                draggingSearch = false;
                sliderValue    = nullptr;
                sliderInt      = nullptr;
            }
            ev.cancel();
            return;
        }
        if (id == 2) { // right button
            if (data == 1 && !selected) mainClick(mouseX, mouseY, true);
            ev.cancel();
            return;
        }
        if (id == 4) { // wheel
            if (selected) scroll += data > 0 ? (picking != 0 ? -3 : -2) : (picking != 0 ? 3 : 2);
            ev.cancel();
            return;
        }
        ev.cancel();
    });

    // Draw the menu over the HUD view only.
    bus.emplaceListener<ll::event::AfterUIRenderEvent>([](ll::event::AfterUIRenderEvent& ev) {
        if (!menuOpen || !isHudView(ev.screenView())) return;
        auto ci = ll::service::getClientInstance();
        if (!ci) return;
        screenW = ci->getGuiData()->mScreenSizeData->clientUIScreenSize->x;
        screenH = ci->getGuiData()->mScreenSizeData->clientUIScreenSize->y;
        auto& ctx  = ev.uiRenderContext();
        Font* font = getFont(ctx);
        if (!font) {
            static bool loggedNoFont = false;
            if (!loggedNoFont) {
                loggedNoFont = true;
                overdose::Overdose::getInstance().getSelf().getLogger().warn(
                    "Overdose: menu font is not available; menu cannot draw"
                );
            }
            return;
        }
        drawGui(ctx, *font);
        ctx.flushText(0.0f, std::nullopt);
        // White arrow pointer with a black edge.
        for (int i = 0; i < 11; i++) {
            float wide = i < 8 ? i * 0.7f + 1.0f : (11 - i) * 1.3f;
            bar(ctx, mouseX, mouseY + i, wide + 1.0f, 1.0f, black);
            if (i > 0 && wide > 1.0f) bar(ctx, mouseX + 0.7f, mouseY + i, wide - 0.7f, 1.0f, white);
        }
    });

    // Save settings about once a second when something changed.
    bus.emplaceListener<ll::event::ClientLevelTickEvent>([](ll::event::ClientLevelTickEvent&) {
        static int saveTick = 0;
        if (++saveTick % 20 == 0) saveIfChanged();
    });
}

} // namespace client::gui
