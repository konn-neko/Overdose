#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Hive map lists fetched from the public Hive API, with a bundled seed list for
// BedWars and an on-disk cache. Ported from BedrockTools (MIT License).
namespace client::hive {

struct MapInfo {
    std::string name;
    std::string season;
    std::string variant;
    std::string imageUrl;
};

struct MapSnapshot {
    std::vector<MapInfo> maps;
    bool                 loading    = false;
    bool                 stale      = false;
    int                  httpStatus = 0;
    std::int64_t         updatedAt  = 0;
    std::string          error;
    std::string          retryAfter;
};

std::string apiGameId(std::string_view gameId);
MapSnapshot mapSnapshot(std::string_view gameId);
std::vector<MapInfo> mapsForVariant(std::string_view gameId, std::string_view variant);
std::vector<std::string> variantsForGame(std::string_view gameId);
void refreshMapsAsync(std::string gameId, bool force);
void clearMapCache();

std::string normalizeVariant(std::string value);
std::string variantLabel(std::string_view variant);
std::string mapRuleKey(std::string_view game, std::string_view variant);
std::vector<std::pair<std::string, std::string>> const& gameOptions();

} // namespace client::hive
