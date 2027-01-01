// Hive map lists and cache adapted from BedrockTools (MIT License,
// Copyright (c) 2026 RadiantByte) - https://github.com/QYCottage/BedrockTools
#include "mod/HiveMaps.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cwchar>
#include <filesystem>
#include <iterator>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <windows.h>
#include <winhttp.h>

#include <nlohmann/json.hpp>

#include "ll/api/mod/NativeMod.h"

namespace client::hive {
namespace {

struct CacheEntry {
    std::vector<MapInfo> maps;
    std::int64_t         updatedAt = 0;
    int                  httpStatus = 0;
    std::string          error;
    std::string          retryAfter;
    bool                 loading = false;
};

std::mutex gMutex;
std::mutex gFileMutex;
std::map<std::string, CacheEntry> gCache;
bool gLoaded = false;
constexpr std::int64_t kCacheSeconds = 3600;

std::string trimSpace(std::string value) {
    auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char c) { return std::isspace(c) != 0; });
    auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char c) { return std::isspace(c) != 0; }).base();
    if (first >= last) return {};
    return std::string(first, last);
}

std::string lowerCopy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string upperCopy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    return value;
}

std::int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::filesystem::path cachePath() {
    return ll::mod::NativeMod::current()->getModDir().parent_path() / "Overdose-hive-maps-cache.json";
}

void seedBundledMapsLocked() {
    auto& entry = gCache["bed"];
    if (!entry.maps.empty()) return;
    entry.updatedAt  = 0;
    entry.httpStatus = 0;
    entry.maps = {
        {"Ablaze", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_ablaze.jpg"},
        {"Amulet", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_amulet.jpg"},
        {"Atlantis", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_atlantis.jpg"},
        {"Belfry", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_belfry.jpg"},
        {"Citadel", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_citadel.jpg"},
        {"Cityscape", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_cityscape.jpg"},
        {"Eggs", "SPRING", "DUOS", "https://cdn.playhive.com/maps/bed_duo_eggs.spring.jpg"},
        {"Enigma", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_enigma.jpg"},
        {"Fairy Garden", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_fairygarden_revamp.jpg"},
        {"Fairytale Forest", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_fairytaleforest.jpg"},
        {"Farmhouse", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_farmhouse.jpg"},
        {"Gates", "SUMMER", "DUOS", "https://cdn.playhive.com/maps/bed_duo_gates.summer.jpg"},
        {"Gates", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_gates.jpg"},
        {"Mithriller", "HALLOWEEN", "DUOS", "https://cdn.playhive.com/maps/bed_duo_mithril.halloween.jpg"},
        {"Mithril", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_mithril.jpg"},
        {"North Pole", "WINTERFEST", "DUOS", "https://cdn.playhive.com/maps/bed_duo_northpole.winterfest.jpg"},
        {"Oasis", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_oasis.jpg"},
        {"Orangewood", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_orangewood.jpg"},
        {"Present Factory", "WINTERFEST", "DUOS", "https://cdn.playhive.com/maps/bed_duo_presentfactory.winterfest.jpg"},
        {"Resurrected", "HALLOWEEN", "DUOS", "https://cdn.playhive.com/maps/bed_duo_resurrected.halloween.jpg"},
        {"Stranded", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_stranded.jpg"},
        {"Vanaheim", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_vanaheim.jpg"},
        {"Vineyard", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_vineyard.jpg"},
        {"Whirlwood", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_whirlwood.jpg"},
        {"Wicked Woods", "NO_SEASON", "DUOS", "https://cdn.playhive.com/maps/bed_duo_wickedwoods.jpg"},
        {"Manor", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_ltm_manor.jpg"},
        {"Greenstead", "NO_SEASON", "MEGA", "https://cdn.playhive.com/maps/bed_mega_greenstead.jpg"},
        {"Kingdom", "SPRING", "MEGA", "https://cdn.playhive.com/maps/bed_mega_kingdom.spring.jpg"},
        {"Kingdom", "WINTERFEST", "MEGA", "https://cdn.playhive.com/maps/bed_mega_kingdom.winterfest.jpg"},
        {"Kingdom", "NO_SEASON", "MEGA", "https://cdn.playhive.com/maps/bed_mega_kingdom.jpg"},
        {"Opulent", "NO_SEASON", "MEGA", "https://cdn.playhive.com/maps/bed_mega_opulent.jpg"},
        {"Plaza", "NO_SEASON", "MEGA", "https://cdn.playhive.com/maps/bed_mega_plaza.jpg"},
        {"Titan", "NO_SEASON", "MEGA", "https://cdn.playhive.com/maps/bed_mega_titan.jpg"},
        {"Aero", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_aero.jpg"},
        {"Arcane", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_arcane.jpg"},
        {"Beehive", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_beehive.jpg"},
        {"Brutaxis", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_brutaxis.jpg"},
        {"Castle", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_castle.jpg"},
        {"Enchantment", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_enchantment.jpg"},
        {"Facility", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_facility.jpg"},
        {"Festive", "WINTERFEST", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_festive.winterfest.jpg"},
        {"Haunted", "HALLOWEEN", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_haunted.halloween.jpg"},
        {"Igloo", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_igloo.jpg"},
        {"Library", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_library.jpg"},
        {"Lighthouse", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_lighthouse.jpg"},
        {"Mushroom", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_mushroom.jpg"},
        {"Trick or Treat", "HALLOWEEN", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_neighborhood.halloween.jpg"},
        {"Neighborhood", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_neighborhood.jpg"},
        {"Oceanic", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_oceanic.jpg"},
        {"Sandstorm", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_sandstorm.jpg"},
        {"Sprout", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_sprout.jpg"},
        {"Svartalfheim", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_svartalfheim.jpg"},
        {"Sway Bells", "WINTERFEST", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_sway.winterfest.jpg"},
        {"Sway", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_sway.jpg"},
        {"Tree Stump", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_treestump.jpg"},
        {"Turris", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_turris.jpg"},
        {"Warped", "NO_SEASON", "REGULAR", "https://cdn.playhive.com/maps/bed_solo_warped.jpg"},
        {"Spring", "SPRING", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_autumn.spring.jpg"},
        {"Summer", "SUMMER", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_autumn.summer.jpg"},
        {"Winter", "WINTERFEST", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_autumn.winterfest.jpg"},
        {"Autumn", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_autumn.jpg"},
        {"Cobalt", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_cobalt.jpg"},
        {"Coven", "HALLOWEEN", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_coven.halloween.jpg"},
        {"Cyberspace", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_cyberspace.jpg"},
        {"Gingerbread", "WINTERFEST", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_gingerbread.winterfest.jpg"},
        {"Grove", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_grove.jpg"},
        {"Hanging Gardens", "SPRING", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_hanginggardens.spring.jpg"},
        {"Hanging Gardens", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_hanginggardens.jpg"},
        {"Jotunheim", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_jotunheim.jpg"},
        {"Lumora", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_lumora.jpg"},
        {"O2", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_o2.jpg"},
        {"Pirates", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_pirates.jpg"},
        {"Prisma", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_prisma.jpg"},
        {"Quantum", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_quantum.jpg"},
        {"Rome", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_rome.jpg"},
        {"Ruins", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_ruins.jpg"},
        {"Serrano", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_serrano.jpg"},
        {"Soul's End", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_soulsend.jpg"},
        {"Summer Coast", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_summercoast.jpg"},
        {"Temple", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_temple.jpg"},
        {"Monster Labs", "HALLOWEEN", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_teslalabs.halloween.jpg"},
        {"Tesla Labs", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_teslalabs.jpg"},
        {"Tropical", "NO_SEASON", "SQUADS", "https://cdn.playhive.com/maps/bed_squad_tropical.jpg"},
    };
}

std::string jsonString(nlohmann::json const& object, char const* key, std::string fallback) {
    if (!object.is_object()) return fallback;
    auto it = object.find(key);
    if (it == object.end() || !it->is_string()) return fallback;
    return it->get<std::string>();
}

void loadCacheLocked() {
    if (gLoaded) return;
    gLoaded = true;
    seedBundledMapsLocked();
    std::lock_guard fileLock(gFileMutex);
    std::ifstream input(cachePath(), std::ios::binary);
    if (!input) return;
    auto root = nlohmann::json::parse(input, nullptr, false);
    if (root.is_discarded() || !root.is_object()) return;
    for (auto const& [game, value] : root.items()) {
        if (!value.is_object()) continue;
        CacheEntry entry;
        if (auto it = value.find("updated_at"); it != value.end() && it->is_number()) {
            entry.updatedAt = it->get<std::int64_t>();
        }
        if (auto it = value.find("status"); it != value.end() && it->is_number_integer()) {
            entry.httpStatus = it->get<int>();
        }
        if (auto maps = value.find("maps"); maps != value.end() && maps->is_array()) {
            for (auto const& item : *maps) {
                if (!item.is_object()) continue;
                std::string name = jsonString(item, "name", {});
                if (name.empty()) continue;
                entry.maps.push_back({
                    std::move(name),
                    jsonString(item, "season", "NO_SEASON"),
                    jsonString(item, "variant", "REGULAR"),
                    jsonString(item, "image", {}),
                });
            }
        }
        if (entry.httpStatus == 404 && entry.error.empty()) {
            entry.error = "Hive does not expose a selectable map list for this game";
        }
        if (entry.maps.empty() && game == "bed") entry.maps = gCache[game].maps;
        gCache[game] = std::move(entry);
    }
}

void saveCache() {
    auto root = nlohmann::json::object();
    {
        std::lock_guard lock(gMutex);
        loadCacheLocked();
        for (auto const& [game, entry] : gCache) {
            auto maps = nlohmann::json::array();
            for (auto const& map : entry.maps) {
                maps.push_back({
                    {"name", map.name},
                    {"season", map.season},
                    {"variant", map.variant},
                    {"image", map.imageUrl},
                });
            }
            root[game] = {
                {"updated_at", entry.updatedAt},
                {"status", entry.httpStatus},
                {"maps", std::move(maps)},
            };
        }
    }
    try {
        std::lock_guard fileLock(gFileMutex);
        auto const path = cachePath();
        if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        if (output) output << root.dump();
    } catch (...) {
    }
}

std::optional<std::vector<MapInfo>> parseMaps(std::string const& body) {
    auto root = nlohmann::json::parse(body, nullptr, false);
    if (root.is_discarded() || !root.is_array()) return std::nullopt;
    std::vector<MapInfo> result;
    for (auto const& item : root) {
        if (!item.is_object()) continue;
        std::string name = jsonString(item, "name", {});
        if (name.empty()) continue;
        result.push_back({
            std::move(name),
            jsonString(item, "season", "NO_SEASON"),
            jsonString(item, "variant", "REGULAR"),
            jsonString(item, "image", {}),
        });
    }
    return result;
}

// ---------------------------------------------------------------------------
// Small WinHTTP GET client (UTF-8 JSON body, Retry-After header).
// ---------------------------------------------------------------------------

struct HttpResponse {
    bool        ok = false;
    int         status = 0;
    std::string body;
    std::string retryAfter;
};

std::wstring widen(std::string_view input) {
    if (input.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), result.data(), size);
    return result;
}

std::string narrow(std::wstring_view input) {
    if (input.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), result.data(), size, nullptr, nullptr);
    return result;
}

struct WinHttpHandle {
    HINTERNET value = nullptr;
    ~WinHttpHandle() {
        if (value) WinHttpCloseHandle(value);
    }
};

HttpResponse httpGet(std::string const& url, int timeoutMs) {
    HttpResponse out;
    std::wstring wideUrl = widen(url);
    if (wideUrl.empty()) return out;

    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    parts.lpszHostName        = host;
    parts.dwHostNameLength    = static_cast<DWORD>(std::size(host));
    parts.lpszUrlPath         = path;
    parts.dwUrlPathLength     = static_cast<DWORD>(std::size(path));
    if (!WinHttpCrackUrl(wideUrl.c_str(), static_cast<DWORD>(wideUrl.size()), 0, &parts)) return out;

    WinHttpHandle session{WinHttpOpen(
        L"Overdose/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    )};
    if (!session.value) return out;
    WinHttpSetTimeouts(session.value, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    WinHttpHandle connection{WinHttpConnect(session.value, host, parts.nPort, 0)};
    if (!connection.value) return out;

    DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle request{WinHttpOpenRequest(
        connection.value,
        L"GET",
        path,
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        flags
    )};
    if (!request.value) return out;

    if (!WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        return out;
    }
    if (!WinHttpReceiveResponse(request.value, nullptr)) return out;

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (WinHttpQueryHeaders(
            request.value,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &status,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX
        )) {
        out.status = static_cast<int>(status);
    }
    out.ok = out.status >= 200 && out.status < 300;

    wchar_t retryBuffer[256]{};
    DWORD   retrySize = sizeof(retryBuffer);
    if (WinHttpQueryHeaders(
            request.value,
            WINHTTP_QUERY_CUSTOM,
            L"Retry-After",
            retryBuffer,
            &retrySize,
            WINHTTP_NO_HEADER_INDEX
        )) {
        out.retryAfter = narrow(std::wstring_view(retryBuffer, wcsnlen(retryBuffer, std::size(retryBuffer))));
    }

    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.value, &available) || available == 0) break;
        std::string chunk(available, '\0');
        DWORD       read = 0;
        if (!WinHttpReadData(request.value, chunk.data(), available, &read) || read == 0) break;
        chunk.resize(read);
        out.body += chunk;
        if (out.body.size() > 4u * 1024u * 1024u) break;
    }
    return out;
}

} // namespace

std::string normalizeVariant(std::string value) {
    value = upperCopy(trimSpace(std::move(value)));
    if (value.empty() || value == "SOLOS" || value == "SOLO") return "REGULAR";
    return value;
}

std::string variantLabel(std::string_view variant) {
    std::string value = normalizeVariant(std::string(variant));
    if (value == "REGULAR") return "Regular";
    std::string result = lowerCopy(value);
    bool        capitalize = true;
    for (char& c : result) {
        if (c == '_' || c == '-') {
            c = ' ';
            capitalize = true;
        } else if (capitalize) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            capitalize = false;
        }
    }
    return result;
}

std::string apiGameId(std::string_view gameId) {
    std::string value = lowerCopy(std::string(gameId));
    std::size_t dash = value.find('-');
    if (dash != std::string::npos) value.resize(dash);
    return value;
}

std::string mapRuleKey(std::string_view game, std::string_view variant) {
    std::string base = upperCopy(apiGameId(game));
    std::string normalized = normalizeVariant(std::string(variant));
    if (normalized == "REGULAR") return base;
    return base + "-" + normalized;
}

std::vector<std::pair<std::string, std::string>> const& gameOptions() {
    static std::vector<std::pair<std::string, std::string>> const options = {
        {"bed", "BedWars"},           {"sky", "SkyWars"},         {"wars", "Treasure Wars"},
        {"sg", "Survival Games"},     {"dr", "DeathRun"},         {"hide", "Hide and Seek"},
        {"murder", "Murder Mystery"}, {"ctf", "Capture The Flag"}, {"drop", "Block Drop"},
        {"ground", "Ground Wars"},    {"build", "Build Battle"},  {"bridge", "The Bridge"},
        {"grav", "Gravity"},
    };
    return options;
}

MapSnapshot mapSnapshot(std::string_view gameId) {
    std::lock_guard lock(gMutex);
    loadCacheLocked();
    std::string game = apiGameId(gameId);
    auto it = gCache.find(game);
    if (it == gCache.end()) return {};
    auto const& entry = it->second;
    MapSnapshot snapshot;
    snapshot.maps       = entry.maps;
    snapshot.loading    = entry.loading;
    snapshot.updatedAt  = entry.updatedAt;
    snapshot.httpStatus = entry.httpStatus;
    snapshot.error      = entry.error;
    snapshot.retryAfter = entry.retryAfter;
    snapshot.stale      = entry.updatedAt == 0 || nowSeconds() - entry.updatedAt >= kCacheSeconds;
    return snapshot;
}

std::vector<MapInfo> mapsForVariant(std::string_view gameId, std::string_view variant) {
    MapSnapshot snapshot = mapSnapshot(gameId);
    std::string wantedRaw = lowerCopy(trimSpace(std::string(variant)));
    std::string wantedNorm = normalizeVariant(std::string(variant));
    std::vector<MapInfo> result;
    std::set<std::string> seen;
    for (auto const& map : snapshot.maps) {
        if (!wantedRaw.empty()) {
            std::string mapRaw = lowerCopy(map.variant);
            std::string mapNorm = normalizeVariant(map.variant.empty() ? std::string("REGULAR") : map.variant);
            if (mapRaw != wantedRaw && mapNorm != wantedNorm) continue;
        }
        std::string key = lowerCopy(map.name);
        if (!seen.insert(key).second) continue;
        result.push_back(map);
    }
    std::sort(result.begin(), result.end(), [](MapInfo const& left, MapInfo const& right) {
        return lowerCopy(left.name) < lowerCopy(right.name);
    });
    return result;
}

std::vector<std::string> variantsForGame(std::string_view gameId) {
    MapSnapshot snapshot = mapSnapshot(gameId);
    std::vector<std::string> result;
    std::set<std::string> seen;
    for (auto const& map : snapshot.maps) {
        std::string value = normalizeVariant(map.variant.empty() ? std::string("REGULAR") : map.variant);
        std::string key = lowerCopy(value);
        if (seen.insert(key).second) result.push_back(std::move(value));
    }
    auto rank = [](std::string_view value) {
        static constexpr std::string_view order[] = {"REGULAR", "DUOS", "TRIOS", "SQUADS", "MEGA", "ROYALE"};
        for (int i = 0; i < static_cast<int>(std::size(order)); ++i)
            if (value == order[i]) return i;
        return 100;
    };
    std::sort(result.begin(), result.end(), [&](std::string const& a, std::string const& b) {
        int ra = rank(a), rb = rank(b);
        return ra == rb ? a < b : ra < rb;
    });
    return result;
}

void refreshMapsAsync(std::string gameId, bool force) {
    std::string game = apiGameId(gameId);
    if (game.empty()) return;
    {
        std::lock_guard lock(gMutex);
        loadCacheLocked();
        auto& entry = gCache[game];
        if (entry.loading) return;
        bool fresh = entry.updatedAt != 0 && nowSeconds() - entry.updatedAt < kCacheSeconds &&
                     (entry.httpStatus == 200 || entry.httpStatus == 404);
        if (!force && fresh) return;
        entry.loading = true;
        entry.error.clear();
        entry.retryAfter.clear();
    }

    std::thread([game]() {
        HttpResponse response = httpGet("https://api.playhive.com/v0/game/map/" + game, 6000);
        std::optional<std::vector<MapInfo>> parsed;
        if (response.ok) parsed = parseMaps(response.body);
        bool shouldSave = false;
        {
            std::lock_guard lock(gMutex);
            auto& entry = gCache[game];
            entry.loading = false;
            entry.httpStatus = response.status;
            entry.retryAfter = response.retryAfter;
            if (response.ok && parsed) {
                entry.maps = std::move(*parsed);
                entry.updatedAt = nowSeconds();
                entry.error.clear();
                shouldSave = true;
            } else if (response.ok) {
                entry.error = "Hive API returned invalid map data";
            } else if (response.status == 404) {
                entry.maps.clear();
                entry.updatedAt = nowSeconds();
                entry.error = "Hive does not expose a selectable map list for this game";
                shouldSave = true;
            } else if (response.status == 429) {
                entry.error = response.retryAfter.empty()
                                ? "Hive API rate limit reached"
                                : "Hive API rate limited; retry after " + response.retryAfter;
            } else if (response.status > 0) {
                entry.error = "Hive API returned HTTP " + std::to_string(response.status);
            } else {
                entry.error = "Hive API request failed";
            }
        }
        if (shouldSave) saveCache();
    }).detach();
}

void clearMapCache() {
    {
        std::lock_guard lock(gMutex);
        gCache.clear();
        seedBundledMapsLocked();
        gLoaded = true;
    }
    std::lock_guard fileLock(gFileMutex);
    std::error_code ec;
    std::filesystem::remove(cachePath(), ec);
}

} // namespace client::hive
