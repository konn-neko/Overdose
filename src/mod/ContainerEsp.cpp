#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "ll/api/event/EventBus.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/deps/input/RectangleArea.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include "mc/world/level/chunk/LevelChunk.h"
#include "mc/world/level/chunk/LevelChunkBlockActorStorage.h"
#include "mod/ClickGui.h"
#include "mod/Overdose.h"

namespace {
struct Found {
    int         x, y, z;
    float       r, g, b;
    std::string key;
};
std::vector<Found> foundList;
glm::mat4x4        viewProj;
float              camX, camY, camZ;
bool               ready = false;

bool colourOf(std::string const& full, Found& f) {
    std::string name = full.substr(full.find(':') + 1);
    f.key            = espKey(full);
    auto set = [&](float r, float g, float b) { f.r = r, f.g = g, f.b = b; return true; };
    if (name == "ender_chest") return set(0.65f, 0.1f, 0.9f);
    if (name == "barrel") return set(0.80f, 0.60f, 0.35f);
    if (name == "hopper" || name == "dispenser" || name == "dropper" || name == "brewing_stand")
        return set(0.6f, 0.6f, 0.65f);
    if (name.ends_with("furnace") || name.ends_with("smoker")) return set(0.9f, 0.5f, 0.2f);
    if (name.ends_with("campfire") || name == "chiseled_bookshelf" || name == "crafter" || name == "decorated_pot")
        return set(0.7f, 0.55f, 0.4f);
    if (name.ends_with("chest")) return set(0.50f, 0.28f, 0.08f);
    if (!name.ends_with("shulker_box")) return false;
    static const std::map<std::string, std::vector<float>> dyes = {
        {"white", {1, 1, 1}},           {"orange", {1, .5f, 0}},        {"magenta", {.9f, .2f, .9f}},
        {"light_blue", {.4f, .7f, 1}},  {"yellow", {1, .9f, .1f}},      {"lime", {.5f, 1, .1f}},
        {"pink", {1, .6f, .7f}},        {"gray", {.35f, .35f, .35f}},   {"light_gray", {.65f, .65f, .65f}},
        {"cyan", {0, .7f, .7f}},        {"purple", {.5f, .1f, .7f}},    {"blue", {.15f, .25f, .9f}},
        {"brown", {.45f, .25f, .1f}},   {"green", {.2f, .5f, .1f}},     {"red", {.9f, .1f, .1f}},
        {"black", {.05f, .05f, .05f}}};
    for (auto& [dye, c] : dyes)
        if (name == dye + "_shulker_box") return set(c[0], c[1], c[2]);
    return set(0.6f, 0.45f, 0.6f); // undyed
}

// LL_TYPE_INSTANCE_HOOK declares _AutoHookCount, used only by auto-register
// hooks. Manual hooks do not use it, so hide the unused-variable warning here.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
LL_TYPE_INSTANCE_HOOK(
    EspCameraHook,
    ll::memory::HookPriority::High,
    LevelRendererPlayer,
    &LevelRendererPlayer::setupCamera,
    void,
    ::mce::Camera& camera,
    float          a
) {
    origin(camera, a);
    glm::mat4x4 view = *camera.viewMatrixStack->top()._m;
    glm::mat4x4 proj = *camera.projectionMatrixStack->top()._m;
    viewProj         = proj * view;
    Vec3& pos        = *this->mCameraPos;
    camX = pos.x, camY = pos.y, camZ = pos.z;
    ready = true;
}
#pragma clang diagnostic pop
} // namespace

#include "mod/Highlight.inl"

void registerContainerEsp() {
    auto& logger = overdose::Overdose::getInstance().getSelf().getLogger();
    if (EspCameraHook::hook() == 0) {
        logger.info("Container ESP camera hook installed");
    } else {
        logger.warn("Container ESP: camera hook failed to install; Container ESP will not work");
    }
    auto& bus = ll::event::EventBus::getInstance();

    // Read the block entities of nearby chunks 4 times a second, and remember
    // containers until they are more than 150 blocks away.
    bus.emplaceListener<ll::event::ClientLevelTickEvent>([](ll::event::ClientLevelTickEvent&) {
        static int                                         tick       = 0;
        static std::map<std::tuple<int, int, int>, Found> known;
        static BlockSource*                                lastRegion = nullptr;
        if (++tick % 5 != 0) return;
        auto ci = ll::service::getClientInstance();
        if (!ci || !client::gui::featureOn("Container ESP")) return;
        auto* player = ci->getLocalPlayer();
        if (!player) return;
        BlockSource& region = player->getDimensionBlockSource();
        if (&region != lastRegion) known.clear(), lastRegion = &region;
        Vec3 at = player->getPosition();
        int  cx = int(std::floor(at.x)) >> 4, cz = int(std::floor(at.z)) >> 4;
        for (int x = cx - 5; x <= cx + 5; x++)
            for (int z = cz - 5; z <= cz + 5; z++) {
                LevelChunk* chunk = region.getChunk(x, z);
                if (!chunk) continue;
                // forget this chunk's old entries, then add what is there now
                std::erase_if(known, [&](auto& e) { return (e.second.x >> 4) == x && (e.second.z >> 4) == z; });
                for (auto& [key, actor] : *chunk->mBlockEntities->mMap) {
                    if (!actor) continue;
                    BlockPos const& p = actor->getPosition();
                    Found           f{p.x, p.y, p.z, 0, 0, 0, {}};
                    if (colourOf(region.getBlock(p).getTypeName(), f)) known[{p.x, p.y, p.z}] = f;
                }
            }
        std::erase_if(known, [&](auto& e) {
            float dx = float(e.second.x) - at.x, dz = float(e.second.z) - at.z;
            return dx * dx + dz * dz > 150.0f * 150.0f;
        });
        foundList.clear();
        for (auto& [key, f] : known) foundList.push_back(f);
    });

    bus.emplaceListener<ll::event::AfterUIRenderEvent>([](ll::event::AfterUIRenderEvent& ev) {
        auto ci = ll::service::getClientInstance();
        if (!ci || !ready || !client::gui::featureOn("Container ESP")) return;
        if (ev.screenView().getScreenName() != "hud_screen") return;
        float w = ci->getGuiData()->mScreenSizeData->clientUIScreenSize->x;
        float h = ci->getGuiData()->mScreenSizeData->clientUIScreenSize->y;

        for (auto& f : foundList) {
                float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
                bool  visible = true;
                for (int i = 0; i < 8 && visible; i++) {
                    glm::vec4 p = viewProj
                                * glm::vec4(
                                    f.x + (i & 1) - camX,
                                    f.y + ((i >> 1) & 1) - camY,
                                    f.z + ((i >> 2) & 1) - camZ,
                                    1.0f
                                );
                    if (p.w < 0.1f) {
                        visible = false;
                        break;
                    }
                    float sx = (p.x / p.w + 1.0f) * 0.5f * w;
                    float sy = (1.0f - p.y / p.w) * 0.5f * h;
                    x0 = sx < x0 ? sx : x0, x1 = sx > x1 ? sx : x1;
                    y0 = sy < y0 ? sy : y0, y1 = sy > y1 ? sy : y1;
                }
                if (visible && x1 > 0 && y1 > 0 && x0 < w && y0 < h)
                    highlight(ev.uiRenderContext(), f, w, h, mce::Color(f.r, f.g, f.b, 1.0f));
        }
    });
}
