// Hive Utils adapted from BedrockTools (MIT License, Copyright (c) 2026
// RadiantByte) - https://github.com/QYCottage/BedrockTools
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <windows.h>

#include <nlohmann/json.hpp>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/memory/Memory.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/network/ClientNetworkHandler.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/json/Value.h"
#include "mc/network/MinecraftPacketIds.h"
#include "mc/network/MinecraftPackets.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/network/PacketSender.h"
#include "mc/network/packet/ChangeDimensionPacket.h"
#include "mc/network/packet/ChangeDimensionPacketPayload.h"
#include "mc/network/packet/CommandRequestPacket.h"
#include "mc/network/packet/CommandRequestPacketPayload.h"
#include "mc/network/packet/ModalFormRequestPacket.h"
#include "mc/network/packet/ModalFormRequestPacketPayload.h"
#include "mc/network/packet/ModalFormResponsePacket.h"
#include "mc/network/packet/ModalFormResponsePacketPayload.h"
#include "mc/network/packet/SetTitlePacket.h"
#include "mc/network/packet/SetTitlePacketPayload.h"
#include "mc/network/packet/TextPacket.h"
#include "mc/network/packet/TextPacketPayload.h"
#include "mc/server/commands/CommandOriginData.h"
#include "mc/server/commands/CommandOriginType.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"
#include "mod/HiveMaps.h"

namespace {

using namespace std::chrono_literals;

std::string trim(std::string value) {
    auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char c) { return std::isspace(c) != 0; });
    auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char c) { return std::isspace(c) != 0; }).base();
    if (first >= last) return {};
    return std::string(first, last);
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::vector<std::string> split(std::string_view value, char delimiter) {
    std::vector<std::string> result;
    std::size_t start = 0;
    while (start <= value.size()) {
        std::size_t end = value.find(delimiter, start);
        if (end == std::string_view::npos) end = value.size();
        std::string part = trim(std::string(value.substr(start, end - start)));
        if (!part.empty()) result.push_back(std::move(part));
        if (end == value.size()) break;
        start = end + 1;
    }
    return result;
}

std::string stripColorCodes(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xC2 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xA7) {
            i += 3;
            continue;
        }
        if (c == 0xA7 && i + 1 < text.size()) {
            i += 2;
            continue;
        }
        out.push_back(text[i]);
        ++i;
    }
    return out;
}

// ---------------------------------------------------------------------------
// DelayedAction (same 3 second cooldown as BedrockTools)
// ---------------------------------------------------------------------------

class DelayedAction {
public:
    using Clock = std::chrono::steady_clock;

    bool schedule(void* client, void* player, int delaySeconds, std::string value, Clock::time_point now = Clock::now()) {
        if (!client || !player) return false;
        std::lock_guard lock(mMutex);
        if (mPending || (mLastAction && now - *mLastAction < std::chrono::seconds(3))) return false;
        mPending = Pending{client, player, now + std::chrono::seconds(std::clamp(delaySeconds, 0, 10)), std::move(value)};
        return true;
    }

    std::optional<std::string> take(void* client, void* player, Clock::time_point now = Clock::now()) {
        std::lock_guard lock(mMutex);
        if (!mPending) return std::nullopt;
        if (!client || !player || client != mPending->client || player != mPending->player) {
            mPending.reset();
            return std::nullopt;
        }
        if (now < mPending->due) return std::nullopt;
        std::string value = std::move(mPending->value);
        mPending.reset();
        mLastAction = now;
        return value;
    }

    void cancel() {
        std::lock_guard lock(mMutex);
        mPending.reset();
    }

    void resetCooldown() {
        std::lock_guard lock(mMutex);
        mLastAction.reset();
    }

private:
    struct Pending {
        void* client;
        void* player;
        Clock::time_point due;
        std::string value;
    };

    std::mutex mMutex;
    std::optional<Pending> mPending;
    std::optional<Clock::time_point> mLastAction;
};

DelayedAction sRequeueAction;

struct PendingMapVote {
    std::uint32_t            formId = 0;
    std::string              formJson;
    std::vector<std::string> normalizedMaps;
    void*                    handler = nullptr;
    std::optional<NetworkIdentifier> source;
    std::chrono::steady_clock::time_point expires{};
};

// Hive Utils session state. The network thread (packet hooks) and the client
// tick thread both use these fields, so every access goes through sSessionMutex.
std::mutex                    sSessionMutex;
std::string                   sCurrentGame;
std::string                   sCurrentTeamColor;
std::string                   sLastCopiedCode;
bool                          sRefreshConnection = true;
std::chrono::steady_clock::time_point sConnectionRepliesUntil{};
std::optional<std::chrono::steady_clock::time_point> sConnectionProbeAt;
void*                         sConnectionClient = nullptr;
void*                         sConnectionPlayer = nullptr;
int                           sDeathCount = 0;
std::optional<PendingMapVote> sPendingVote;

void applyPendingMapVote(PendingMapVote const& pending, std::string const& game);
void replayPendingMapVote(PendingMapVote const& pending);

// ---------------------------------------------------------------------------
// Packet helpers
// ---------------------------------------------------------------------------

ClientInstance* currentClient() {
    auto ci = ll::service::getClientInstance();
    return ci.as_ptr();
}

std::string textMessage(TextPacketPayload const& payload) {
    auto const& body = payload.mBody.get();
    if (auto const* item = std::get_if<TextPacketPayload::AuthorAndMessage>(&body)) return item->mMessage.get();
    if (auto const* item = std::get_if<TextPacketPayload::MessageOnly>(&body)) return item->mMessage.get();
    if (auto const* item = std::get_if<TextPacketPayload::MessageAndParams>(&body)) return item->mMessage.get();
    return {};
}

std::string textAuthor(TextPacketPayload const& payload) {
    auto const& body = payload.mBody.get();
    if (auto const* item = std::get_if<TextPacketPayload::AuthorAndMessage>(&body)) return item->mAuthor.get();
    return {};
}

bool isPlayerChat(TextPacketPayload const& payload) {
    auto const& body = payload.mBody.get();
    if (auto const* item = std::get_if<TextPacketPayload::AuthorAndMessage>(&body)) {
        return !item->mAuthor.get().empty() && item->mType == TextPacketType::Chat;
    }
    return false;
}

bool sendCommand(ClientInstance* client, std::string const& command) {
    if (!client || command.empty() || !client->getLocalPlayer()) return false;
    auto packet = MinecraftPackets::createPacket(MinecraftPacketIds::CommandRequest);
    if (!packet) return false;
    auto* request = static_cast<CommandRequestPacket*>(packet.get());
    auto& payload = static_cast<CommandRequestPacketPayload&>(*request);
    payload.mCommand.get() = command;
    payload.mOrigin.get().mType = CommandOriginType::Player;
    payload.mInternalSource = false;
    client->getPacketSender().sendToServer(*request);
    return true;
}

bool sendChat(ClientInstance* client, std::string const& message) {
    if (!client || message.empty()) return false;
    LocalPlayer* player = client->getLocalPlayer();
    if (!player) return false;
    std::string author = player->mName.get();
    TextPacket packet = TextPacketPayload::createChat(author, message, std::nullopt, "", "");
    client->getPacketSender().sendToServer(packet);
    return true;
}

bool sendModalResponse(std::uint32_t formId, int buttonIndex) {
    ClientInstance* client = currentClient();
    if (!client || !client->getLocalPlayer()) return false;
    auto packet = MinecraftPackets::createPacket(MinecraftPacketIds::ModalFormResponse);
    if (!packet) return false;
    auto* response = static_cast<ModalFormResponsePacket*>(packet.get());
    auto& payload = static_cast<ModalFormResponsePacketPayload&>(*response);
    payload.mFormId = formId;
    payload.mJSONResponse.get() = Json::Value(static_cast<int64>(buttonIndex));
    client->getPacketSender().sendToServer(*response);
    return true;
}

bool setClipboardText(std::string const& text) {
    int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) return false;
    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);

    bool opened = false;
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (OpenClipboard(nullptr)) {
            opened = true;
            break;
        }
        Sleep(10);
    }
    if (!opened) return false;
    EmptyClipboard();
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (wide.size() + 1) * sizeof(wchar_t));
    if (!memory) {
        CloseClipboard();
        return false;
    }
    if (void* dst = GlobalLock(memory)) {
        memcpy(dst, wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(memory);
    } else {
        GlobalFree(memory);
        CloseClipboard();
        return false;
    }
    if (!SetClipboardData(CF_UNICODETEXT, memory)) {
        GlobalFree(memory);
        CloseClipboard();
        return false;
    }
    CloseClipboard();
    return true;
}

// ---------------------------------------------------------------------------
// Game/map rules
// ---------------------------------------------------------------------------

std::vector<std::string> mapsForGame(
    std::map<std::string, std::vector<std::string>> const& preferences,
    std::string_view game
) {
    if (preferences.empty() || game.empty()) return {};
    std::string wanted = lower(trim(std::string(game)));
    auto findKey = [&](std::string const& key) -> std::vector<std::string> {
        for (auto const& [candidate, values] : preferences) {
            if (lower(trim(candidate)) == key) return values;
        }
        return {};
    };
    auto exact = findKey(wanted);
    if (!exact.empty()) return exact;
    std::size_t dash = wanted.find('-');
    if (dash == std::string::npos) {
        for (char const* suffix : {"-solos", "-solo", "-regular", "-duos", "-squads"}) {
            auto fallback = findKey(wanted + suffix);
            if (!fallback.empty()) return fallback;
        }
    } else {
        std::string suffix = wanted.substr(dash + 1);
        if (suffix == "solos" || suffix == "solo" || suffix == "regular") {
            auto fallback = findKey(wanted.substr(0, dash));
            if (!fallback.empty()) return fallback;
        }
    }
    return findKey("*");
}

bool isKnownHiveGame(std::string_view value) {
    std::string normalized = lower(trim(std::string(value)));
    if (normalized.empty()) return false;
    static constexpr std::string_view prefixes[] = {
        "hub", "replay", "bed", "sky", "wars", "sg", "dr", "hide", "murder", "ctf",
        "drop", "ground", "build", "bridge", "grav", "party", "mob", "gi", "just", "arcade",
    };
    for (auto prefix : prefixes) {
        if (normalized == prefix || normalized.rfind(std::string(prefix) + "-", 0) == 0) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Requeue, connection probe and incoming text handling
// ---------------------------------------------------------------------------

void requeue(bool immediate = false) {
    if (!client::gui::featureOn("Hive Utils")) return;
    std::string game;
    {
        std::lock_guard lock(sSessionMutex);
        if (sCurrentGame.empty() || sRefreshConnection) return;
        if (lower(sCurrentGame).find("hub") != std::string::npos) return;
        game = sCurrentGame;
    }
    ClientInstance* client = currentClient();
    void* player = client ? static_cast<void*>(client->getLocalPlayer()) : nullptr;
    if (immediate) sRequeueAction.cancel();
    sRequeueAction.schedule(
        client,
        player,
        immediate ? 0 : hiveRequeueDelay,
        hiveUseHub ? "/hub" : "/q " + game
    );
}

void resetRequeueCooldown() { sRequeueAction.resetCooldown(); }

void processPendingRequeue(ClientInstance* client) {
    if (!client::gui::featureOn("Hive Utils")) {
        sRequeueAction.cancel();
        return;
    }
    auto const now = std::chrono::steady_clock::now();
    void* player = client ? static_cast<void*>(client->getLocalPlayer()) : nullptr;
    bool probeDue = false;
    {
        std::lock_guard lock(sSessionMutex);
        bool refresh = std::exchange(sRefreshConnection, false);
        if (refresh || static_cast<void*>(client) != sConnectionClient || player != sConnectionPlayer) {
            sConnectionClient = client;
            sConnectionPlayer = player;
            sRequeueAction.cancel();
            sRequeueAction.resetCooldown();
            sCurrentGame.clear();
            sCurrentTeamColor.clear();
            sLastCopiedCode.clear();
            sDeathCount = 0;
            sConnectionProbeAt.reset();
            if (player) sConnectionProbeAt = now + 500ms;
            sConnectionRepliesUntil = {};
        }
        if (sConnectionProbeAt && now >= *sConnectionProbeAt) {
            probeDue = true;
            sConnectionRepliesUntil = now + 5s;
        }
    }
    if (probeDue) {
        bool sent = sendCommand(client, "/connection");
        std::lock_guard lock(sSessionMutex);
        if (sent) {
            sConnectionProbeAt.reset();
        } else {
            sConnectionProbeAt = now + 500ms;
            sConnectionRepliesUntil = {};
        }
    }

    auto command = sRequeueAction.take(client, player);
    if (command) {
        bool gameReady = false;
        {
            std::lock_guard lock(sSessionMutex);
            gameReady = !sCurrentGame.empty() && lower(sCurrentGame).find("hub") == std::string::npos;
        }
        if (gameReady) sendCommand(client, *command);
    }
}

bool captureConnectionMessage(TextPacketPayload const& payload, std::string const& message) {
    if (!textAuthor(payload).empty()) return false;
    {
        std::lock_guard lock(sSessionMutex);
        if (sRefreshConnection) return false;
        if (std::chrono::steady_clock::now() >= sConnectionRepliesUntil) return false;
    }

    std::optional<std::string> detectedGame;
    auto lines = split(lower(stripColorCodes(message)), '\n');
    if (lines.empty()) return false;
    for (auto const& line : lines) {
        std::string_view reply = line;
        if (reply.starts_with("\xC2\xBB ")) reply.remove_prefix(3);
        if (!reply.starts_with("you are connected") && !reply.starts_with("you are currently connected") &&
            !reply.starts_with("connected to server") && !reply.starts_with("server ip:") &&
            !reply.starts_with("server address:")) {
            return false;
        }
        constexpr std::string_view marker = "server name";
        auto name = reply.find(marker);
        if (name == std::string_view::npos) continue;
        auto server = trim(std::string(reply.substr(name + marker.size())));
        if (server.starts_with(':')) server = trim(server.substr(1));
        auto separator = server.find_first_of(" \t\r");
        if (separator != std::string::npos) server.resize(separator);
        auto suffix = server.find_last_not_of("0123456789-_.");
        if (suffix == std::string::npos) continue;
        server.resize(suffix + 1);
        if (isKnownHiveGame(server)) detectedGame = std::move(server);
    }

    std::string resolvedGame;
    std::optional<PendingMapVote> pending;
    {
        std::lock_guard lock(sSessionMutex);
        // Re-check the reply window in the same lock that commits the result.
        if (sRefreshConnection || std::chrono::steady_clock::now() >= sConnectionRepliesUntil) return false;
        if (detectedGame) {
            resolvedGame = *detectedGame;
            if (*detectedGame != sCurrentGame) {
                sRequeueAction.cancel();
                sCurrentGame = std::move(*detectedGame);
            }
        }
        pending = std::move(sPendingVote);
        sPendingVote.reset();
    }
    if (pending) applyPendingMapVote(*pending, resolvedGame);
    return true;
}

bool titleShouldRequeue(std::string const& text) {
    if (!hiveAutoRequeue || !hiveAutoRequeueSoloMode) return false;
    std::string title = stripColorCodes(text);
    return title == "You died!" || title.starts_with("You're spectating the");
}

bool textShouldRequeue(std::string const& text) {
    if (hiveAutoRequeue && hiveAutoRequeueGameOver) {
        std::string message = trim(lower(stripColorCodes(text)));
        if (message == "game over!" || message == "\xC2\xBB game over!") return true;
    }
    if (hiveAutoRequeue && hiveAutoRequeueTeamElimination) {
        std::string teamColor;
        {
            std::lock_guard lock(sSessionMutex);
            if (text.length() > 27 && text.substr(12, 15) == "You are on the ") {
                sCurrentTeamColor = text.substr(27, text.length() - 28);
            }
            teamColor = sCurrentTeamColor;
        }
        if (!teamColor.empty() &&
            text.find("\xC2\xA7" "7has been \xC2\xA7" "cELIMINATED\xC2\xA7" "7!") != std::string::npos &&
            text.find(teamColor) != std::string::npos) {
            return true;
        }
    }
    if (hiveAutoRequeue && hiveAutoRequeueSoloMode) {
        if (text.rfind("\xC2\xA7" "a\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "eYou finished all maps and came in", 0) == 0 ||
            text.rfind("\xC2\xA7" "a\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "eYou finished in", 0) == 0) {
            return true;
        }
    }
    if (hiveRoleMurderer && text == "\xC2\xA7" "c\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "c\xC2\xA7" "lMurderer") return true;
    if (hiveRoleSheriff && text == "\xC2\xA7" "9\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "9\xC2\xA7" "lSheriff") return true;
    if (hiveRoleInnocent && text == "\xC2\xA7" "a\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "a\xC2\xA7" "lInnocent") return true;
    if (hiveRoleDeath && text == "\xC2\xA7" "d\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "bYou are a \xC2\xA7" "cDeath") return true;
    if (hiveRoleRunner && text == "\xC2\xA7" "d\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "bYou are a \xC2\xA7" "aRunner") return true;
    if (hiveRoleHider && text == "\xC2\xA7" "e\xC2\xA7" "l\xC2\xBB \xC2\xA7" "rYou are a \xC2\xA7" "eHIDER") return true;
    if (hiveRoleSeeker && text == "\xC2\xA7" "c\xC2\xA7" "l\xC2\xBB \xC2\xA7" "rYou are a \xC2\xA7" "cSEEKER") return true;
    return false;
}

void handleDeathCounter(std::string const& text) {
    bool const started = text == "\xC2\xA7" "a\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "bThe game has started! Run!";
    bool const died = hiveDeathCountEnabled &&
                      text == "\xC2\xA7" "c\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "cYou died!";
    if (!started && !died) return;
    bool shouldRequeue = false;
    {
        std::lock_guard lock(sSessionMutex);
        if (lower(sCurrentGame) != "dr") return;
        if (started) sDeathCount = 0;
        if (died) {
            ++sDeathCount;
            if (sDeathCount >= std::max(1, hiveDeathCountLimit)) {
                sDeathCount = 0;
                shouldRequeue = true;
            }
        }
    }
    if (shouldRequeue) requeue();
}

void handleAnnounceVote(std::string const& message) {
    if (!hiveAnnounceVote) return;
    std::string clean = trim(stripColorCodes(message));
    if (clean.rfind("\xC2\xBB ", 0) == 0) clean.erase(0, 3);
    static constexpr std::string_view prefix = "You voted for ";
    if (clean.rfind(prefix, 0) != 0) return;
    std::string map = trim(clean.substr(prefix.size()));
    if (map.empty()) return;
    std::string output = hiveAnnounceVoteMessage;
    for (std::size_t pos = output.find("{map}"); pos != std::string::npos; pos = output.find("{map}", pos + map.size())) {
        output.replace(pos, 5, map);
    }
    sendChat(currentClient(), output);
}

void handleMapAvoider(std::string const& message) {
    if (!hiveMapAvoider) return;
    std::string game;
    {
        std::lock_guard lock(sSessionMutex);
        game = sCurrentGame;
    }
    if (game.empty()) return;
    auto avoided = mapsForGame(client::gui::hiveAvoidPreferencesSnapshot(), game);
    if (avoided.empty()) return;
    std::string clean = trim(stripColorCodes(message));
    std::string cleanLower = lower(clean);
    std::size_t won = cleanLower.find(" won with ");
    if (won == std::string::npos) return;
    std::string map = trim(clean.substr(0, won));
    if (map.rfind("\xC2\xBB ", 0) == 0) map = trim(map.substr(3));
    std::string mapLower = lower(map);
    for (auto const& configured : avoided) {
        std::string configuredLower = lower(trim(configured));
        if (!configuredLower.empty() &&
            (mapLower == configuredLower || mapLower.find(configuredLower) != std::string::npos ||
             configuredLower.find(mapLower) != std::string::npos)) {
            requeue();
            return;
        }
    }
}

void handleAutoAccept(std::string const& message) {
    std::string clean = trim(stripColorCodes(message));
    static constexpr std::string_view friendPrefix = "You received a friend invite from ";
    if (hiveAutoAcceptFriend && clean.rfind(friendPrefix, 0) == 0) {
        std::string name = trim(clean.substr(friendPrefix.size()));
        while (!name.empty() && (name.back() == '.' || name.back() == '!' || name.back() == ' ')) name.pop_back();
        if (!name.empty()) sendCommand(currentClient(), "/f accept \"" + name + "\"");
    }
    static constexpr std::string_view partySuffix = " wants you to join their party!";
    std::size_t party = clean.find(partySuffix);
    if (hiveAutoAcceptParty && party != std::string::npos) {
        std::string name = trim(clean.substr(0, party));
        std::size_t marker = name.rfind("\xC2\xBB ");
        if (marker != std::string::npos) name = trim(name.substr(marker + 3));
        if (!name.empty()) sendCommand(currentClient(), "/p accept \"" + name + "\"");
    }
}

bool shouldHideText(std::string const& message) {
    if (hiveHidePromoMessages && message.find("\xC2\xA7" "6[\xC2\xA7" "e!\xC2\xA7" "6]") != std::string::npos) return true;
    if (hiveHideUnusedUnlocks &&
        message == "\xC2\xA7" "a\xC2\xA7" "l\xC2\xBB \xC2\xA7" "rYou have unused unlocks in your Locker!") {
        return true;
    }
    if (hiveHidePlayerJoined &&
        std::regex_search(message, std::regex("joined\\. \xC2\xA7" "8\\[\\d+/\\d+\\]"))) {
        return true;
    }
    if (hiveHideUnrankedPlayerMessages &&
        message.find(" \xC2\xA7" "7\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r") != std::string::npos &&
        message.rfind("\xC2\xA7" "7", 0) == 0) {
        return true;
    }
    if (hiveHideHivePlusMessages &&
        message.find("\xC2\xA7" "8 [\xC2\xA7" "a+\xC2\xA7" "8] \xC2\xA7" "7\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r") != std::string::npos) {
        return true;
    }
    if (hiveHideNoTeaming &&
        message == "\xC2\xA7" "c\xC2\xA7" "l\xC2\xBB \xC2\xA7" "r\xC2\xA7" "c\xC2\xA7" "lNo teaming! \xC2\xA7" "r\xC2\xA7" "6Teamers will be banned.") {
        return true;
    }
    return false;
}

void handleCustomServerTitle(std::string const& text) {
    if (!hiveCopyCustomServerCode) return;
    std::string clean = trim(stripColorCodes(text));
    static constexpr std::string_view prefix = "Join Code:";
    if (clean.rfind(prefix, 0) != 0) return;
    std::string code = trim(clean.substr(prefix.size()));
    if (code.empty()) return;
    {
        std::lock_guard lock(sSessionMutex);
        if (code == sLastCopiedCode) return;
        sLastCopiedCode = code;
    }
    setClipboardText(hiveCopyCustomServerCodeCommand ? "/cs " + code : code);
}

std::optional<int> preferredMapIndexIn(
    std::vector<std::string> const& normalizedMaps,
    std::vector<std::string> const& prefs,
    std::size_t*                    rank = nullptr
) {
    if (normalizedMaps.empty() || prefs.empty()) return std::nullopt;
    for (std::size_t p = 0; p < prefs.size(); ++p) {
        std::string wanted = lower(trim(prefs[p]));
        if (wanted.empty()) continue;
        for (std::size_t i = 0; i < normalizedMaps.size(); ++i) {
            if (normalizedMaps[i] == wanted) {
                if (rank) *rank = p;
                return static_cast<int>(i);
            }
        }
    }
    return std::nullopt;
}

void applyPendingMapVote(PendingMapVote const& pending, std::string const& game) {
    std::optional<int> index;
    if (!game.empty()) {
        auto prefs = client::gui::hiveVotePreferencesSnapshot();
        index      = preferredMapIndexIn(pending.normalizedMaps, mapsForGame(prefs, game));
    }
    if (index && sendModalResponse(pending.formId, *index)) return;
    replayPendingMapVote(pending);
}

void expirePendingMapVote() {
    std::optional<PendingMapVote> pending;
    {
        std::lock_guard lock(sSessionMutex);
        if (!sPendingVote || std::chrono::steady_clock::now() < sPendingVote->expires) return;
        pending = std::move(*sPendingVote);
        sPendingVote.reset();
    }
    replayPendingMapVote(*pending);
}

bool handleMapVoteModal(ModalFormRequestPacket const& packet, void* handler, NetworkIdentifier const& source) {
    if (!client::gui::featureOn("Hive Utils") || !hiveAutoMapVote) return false;
    auto const& payload = static_cast<ModalFormRequestPacketPayload const&>(packet);
    auto form = nlohmann::json::parse(payload.mFormJSON, nullptr, false);
    if (form.is_discarded() || !form.is_object()) return false;
    auto titleIt = form.find("title");
    auto buttonsIt = form.find("buttons");
    if (titleIt == form.end() || !titleIt->is_string() || buttonsIt == form.end() || !buttonsIt->is_array()) return false;
    if (lower(trim(stripColorCodes(titleIt->get<std::string>()))) != "choose map") return false;

    std::vector<std::string> maps;
    for (auto const& button : *buttonsIt) {
        if (!button.is_object()) {
            maps.emplace_back();
            continue;
        }
        auto textIt = button.find("text");
        if (textIt == button.end() || !textIt->is_string()) {
            maps.emplace_back();
            continue;
        }
        std::string name = textIt->get<std::string>();
        std::size_t newline = name.find('\n');
        if (newline != std::string::npos) name.resize(newline);
        name = trim(stripColorCodes(name));
        maps.push_back(std::move(name));
    }
    std::vector<std::string> normalized;
    normalized.reserve(maps.size());
    for (auto const& map : maps) normalized.push_back(lower(trim(map)));

    // After a dimension change the vote form can arrive before the /connection
    // reply. Hold the form and answer it when the reply names the game. If no
    // preferred map matches (or the reply never comes), replay the form so the
    // player can still vote.
    PendingMapVote pending;
    pending.formId         = payload.mFormId;
    pending.formJson       = payload.mFormJSON;
    pending.normalizedMaps = std::move(normalized);
    pending.handler        = handler;
    pending.source.emplace(source);
    pending.expires        = std::chrono::steady_clock::now() + 3s;

    std::string game;
    bool gameReady = false;
    std::optional<PendingMapVote> previous;
    {
        std::lock_guard lock(sSessionMutex);
        game = sCurrentGame;
        gameReady = !sRefreshConnection && !game.empty();
        if (!gameReady) {
            if (sPendingVote) previous = std::move(*sPendingVote);
            sPendingVote = std::move(pending);
        }
    }
    if (gameReady) {
        auto prefs = client::gui::hiveVotePreferencesSnapshot();
        auto index = preferredMapIndexIn(pending.normalizedMaps, mapsForGame(prefs, game));
        return index && sendModalResponse(payload.mFormId, *index);
    }
    if (previous) replayPendingMapVote(*previous);
    return true;
}

// Returns true when the text packet must not be passed to the game.
bool processTextPacket(TextPacketPayload const& payload) {
    std::string message = textMessage(payload);
    if (captureConnectionMessage(payload, message)) {
        return !hiveShowConnectionMessages;
    }
    if (!isPlayerChat(payload)) {
        if (message.find("Could not connect") != std::string::npos ||
            message.find("server is full") != std::string::npos) {
            resetRequeueCooldown();
            requeue();
        }
        handleAnnounceVote(message);
        handleDeathCounter(message);
        handleMapAvoider(message);
        handleAutoAccept(message);
        if (textShouldRequeue(message)) requeue();
    }
    return shouldHideText(message);
}

// ---------------------------------------------------------------------------
// Hooks
// ---------------------------------------------------------------------------
//
// The text/title/modal packet handlers and LocalPlayer::changeDimension are not
// exported by the LeviLamina import library. The vtable slot is found with
// ll::memory::getVtableIndex and the function behind that slot is hooked when
// the live handler/player object is available (the same runtime-hook approach
// Fullbright uses). The live network handler is captured by the exported
// resource-pack packet hook in ForceGlobalRp.cpp during server login.

static_assert(sizeof(void (ClientNetworkHandler::*)(NetworkIdentifier const&, TextPacket const&)) == sizeof(void*));
static_assert(
    sizeof(void (ClientNetworkHandler::*)(NetworkIdentifier const&, SetTitlePacket const&)) == sizeof(void*)
);
static_assert(
    sizeof(void (ClientNetworkHandler::*)(NetworkIdentifier const&, ModalFormRequestPacket const&)) == sizeof(void*)
);
static_assert(sizeof(void (LocalPlayer::*)(ChangeDimensionPacket const&)) == sizeof(void*));

using TextHandleFn    = void (*)(void*, NetworkIdentifier const&, TextPacket const&);
using TitleHandleFn   = void (*)(void*, NetworkIdentifier const&, SetTitlePacket const&);
using ModalHandleFn   = void (*)(void*, NetworkIdentifier const&, ModalFormRequestPacket const&);
using DimensionHandleFn = void (*)(void*, ChangeDimensionPacket const&);

TextHandleFn      sTextOriginal = nullptr;
TitleHandleFn     sTitleOriginal = nullptr;
ModalHandleFn     sModalOriginal = nullptr;
DimensionHandleFn sDimensionOriginal = nullptr;

void textDetour(void* self, NetworkIdentifier const& source, TextPacket const& packet) {
    if (client::gui::featureOn("Hive Utils")) {
        auto const& payload = static_cast<TextPacketPayload const&>(packet);
        if (processTextPacket(payload)) return;
    }
    if (sTextOriginal) sTextOriginal(self, source, packet);
}

void titleDetour(void* self, NetworkIdentifier const& source, SetTitlePacket const& packet) {
    if (client::gui::featureOn("Hive Utils")) {
        auto const& payload = static_cast<SetTitlePacketPayload const&>(packet);
        if (payload.mType == SetTitlePacketPayload::TitleType::Title ||
            payload.mType == SetTitlePacketPayload::TitleType::Subtitle) {
            std::string const& text = payload.mTitleText.get();
            handleCustomServerTitle(text);
            if (titleShouldRequeue(text)) requeue();
        }
    }
    if (sTitleOriginal) sTitleOriginal(self, source, packet);
}

void replayPendingMapVote(PendingMapVote const& pending) {
    if (!sModalOriginal || !pending.handler || !pending.source) return;
    if (client::net::clientNetworkHandler.load() != pending.handler) return;
    ModalFormRequestPacket packet(static_cast<uint>(pending.formId), pending.formJson);
    sModalOriginal(pending.handler, *pending.source, packet);
}

void modalDetour(void* self, NetworkIdentifier const& source, ModalFormRequestPacket const& packet) {
    if (handleMapVoteModal(packet, self, source)) return;
    if (sModalOriginal) sModalOriginal(self, source, packet);
}

void dimensionDetour(void* self, ChangeDimensionPacket const& packet) {
    sRequeueAction.cancel();
    auto const& payload = static_cast<ChangeDimensionPacketPayload const&>(packet);
    if (payload.mDimensionId.get().mValue == 0) {
        std::lock_guard lock(sSessionMutex);
        sRefreshConnection = true;
    }
    if (sDimensionOriginal) sDimensionOriginal(self, packet);
}

std::optional<uint> textVtableSlot() {
    return ll::memory::getVtableIndex(
        static_cast<void (ClientNetworkHandler::*)(NetworkIdentifier const&, TextPacket const&)>(
            &ClientNetworkHandler::handle
        )
    );
}

std::optional<uint> titleVtableSlot() {
    return ll::memory::getVtableIndex(
        static_cast<void (ClientNetworkHandler::*)(NetworkIdentifier const&, SetTitlePacket const&)>(
            &ClientNetworkHandler::handle
        )
    );
}

std::optional<uint> modalVtableSlot() {
    return ll::memory::getVtableIndex(
        static_cast<void (ClientNetworkHandler::*)(NetworkIdentifier const&, ModalFormRequestPacket const&)>(
            &ClientNetworkHandler::handle
        )
    );
}

std::optional<uint> dimensionVtableSlot() {
    return ll::memory::getVtableIndex(
        static_cast<void (LocalPlayer::*)(ChangeDimensionPacket const&)>(&LocalPlayer::changeDimension)
    );
}

ClientNetworkHandler* currentNetworkHandler() {
    void* captured = client::net::clientNetworkHandler.load();
    return captured ? static_cast<ClientNetworkHandler*>(captured) : nullptr;
}

bool hookVirtualTarget(void* instance, std::optional<uint> slot, void* detour, void** original) {
    if (*original) return true;
    if (!instance || !slot) return false;
    void** vtable = *reinterpret_cast<void***>(instance);
    if (!vtable) return false;
    void* target = vtable[*slot];
    if (!target) return false;
    ll::memory::hook(target, detour, original, ll::memory::HookPriority::Normal);
    return *original != nullptr;
}

std::mutex sHookMutex;
bool sLoggedHookInstall = false;
bool sLoggedHookFailure = false;
bool sHookWaitStarted   = false;
std::chrono::steady_clock::time_point sHookWaitSince{};

bool packetHooksInstalled() { return sTextOriginal && sTitleOriginal && sModalOriginal; }
bool allHooksInstalled() { return packetHooksInstalled() && sDimensionOriginal; }

void warnHookProblem() {
    if (sLoggedHookFailure) return;
    sLoggedHookFailure = true;
    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (!packetHooksInstalled()) {
        if (!currentNetworkHandler()) {
            logger.warn(
                "Hive Utils: packet hooks did not install because the network handler was never captured; "
                "Hive Utils features will not work"
            );
        } else {
            logger.warn(
                "Hive Utils: packet hooks did not install on the network handler; Hive Utils features will not work"
            );
        }
    } else {
        logger.warn("Hive Utils: change-dimension hook did not install; Hive Utils may miss dimension changes");
    }
}

void ensureVtableHooks(bool handlerOnly = false) {
    std::lock_guard lock(sHookMutex);
    auto const      now = std::chrono::steady_clock::now();
    bool            attempted = false;
    bool            failed    = false;

    if (!packetHooksInstalled()) {
        if (ClientNetworkHandler* handler = currentNetworkHandler()) {
            attempted = true;
            failed |= !hookVirtualTarget(handler, textVtableSlot(), reinterpret_cast<void*>(&textDetour), reinterpret_cast<void**>(&sTextOriginal));
            failed |= !hookVirtualTarget(handler, titleVtableSlot(), reinterpret_cast<void*>(&titleDetour), reinterpret_cast<void**>(&sTitleOriginal));
            failed |= !hookVirtualTarget(handler, modalVtableSlot(), reinterpret_cast<void*>(&modalDetour), reinterpret_cast<void**>(&sModalOriginal));
        }
    }
    if (!handlerOnly && !sDimensionOriginal) {
        if (ClientInstance* client = currentClient()) {
            if (LocalPlayer* player = client->getLocalPlayer()) {
                attempted = true;
                failed |= !hookVirtualTarget(player, dimensionVtableSlot(), reinterpret_cast<void*>(&dimensionDetour), reinterpret_cast<void**>(&sDimensionOriginal));
            }
        }
    }

    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (allHooksInstalled()) {
        if (!sLoggedHookInstall) {
            sLoggedHookInstall = true;
            logger.info("Hive Utils hooks installed");
        }
        return;
    }

    if (attempted && failed) warnHookProblem();

    if (handlerOnly) return;

    bool inWorld = false;
    if (ClientInstance* client = currentClient()) inWorld = client->getLocalPlayer() != nullptr;
    if (!inWorld) {
        sHookWaitStarted = false;
        return;
    }
    if (!sHookWaitStarted) {
        sHookWaitStarted = true;
        sHookWaitSince   = now;
    }
    if (now - sHookWaitSince >= 5s) warnHookProblem();
}

} // namespace

namespace client::hiveutils {

void requeueNow() { requeue(true); }

void onNetworkHandlerCaptured() { ensureVtableHooks(true); }

} // namespace client::hiveutils

void registerHiveUtils() {
    ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientLevelTickEvent>(
        [](ll::event::ClientLevelTickEvent&) {
            ensureVtableHooks();
            expirePendingMapVote();
            if (!client::gui::featureOn("Hive Utils")) {
                sRequeueAction.cancel();
                return;
            }
            processPendingRequeue(currentClient());
        }
    );
}
