// main.cpp - the Geode side of Pathfinder.
//
// For now:
//  - "[dump]" lines: physics values IDA's pseudocode can't show (defaults, hitboxes, vtables),
//    written on the first level start.
//  - "[trace]" lines: player 1 after every physics step for the first 10 s of each attempt, plus
//    every press/release. tests/replay.cpp replays them in the simulator and reports the first
//    step where the two disagree.
//  - "[verify]" lines (Verify.cpp): the simulator runs beside the game on the real level and
//    the first difference is logged.
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include "Verify.hpp"
#include <cstring>

using namespace geode::prelude;

namespace {

template <class T>
T rd(void const* base, size_t off) {
    T v;
    std::memcpy(static_cast<void*>(&v), static_cast<uint8_t const*>(base) + off, sizeof(T));
    return v;
}

void dumpPlayer(char const* name, PlayerObject* p) {
    if (!p) return;
    log::info("[dump] {} jumpVelocity+1984={} speedMultiplier+1976={} gravity+1992={}",
              name, rd<double>(p, 1984), rd<double>(p, 1976), rd<double>(p, 1992));
    log::info("[dump] {} playerSpeed+2548={} vehicleSize+2544={} size+2736={} gravityMod+2948={}",
              name, rd<float>(p, 2548), rd<float>(p, 2544), rd<float>(p, 2736), rd<float>(p, 2948));
    log::info("[dump] {} w/h+1160/1164={}/{} scale+764/768={}/{} rectMul+916/920={}/{} abs+877={} rot90+912={} obb+744={}",
              name, rd<float>(p, 1160), rd<float>(p, 1164), rd<float>(p, 764), rd<float>(p, 768),
              rd<float>(p, 916), rd<float>(p, 920), (int)rd<uint8_t>(p, 877), (int)rd<uint8_t>(p, 912),
              (int)rd<uint8_t>(p, 744));
    log::info("[dump] {} boxOffset+716={},{} pos+2704={},{} flags2017/2020/2021={}/{}/{} 3136/3140/3141/3142={}/{}/{}/{}",
              name, rd<float>(p, 716), rd<float>(p, 720), rd<float>(p, 2704), rd<float>(p, 2708),
              (int)rd<uint8_t>(p, 2017), (int)rd<uint8_t>(p, 2020), (int)rd<uint8_t>(p, 2021),
              (int)rd<uint8_t>(p, 3136), (int)rd<uint8_t>(p, 3140), (int)rd<uint8_t>(p, 3141), (int)rd<uint8_t>(p, 3142));
    auto const cached = rd<CCRect>(p, 856);
    log::info("[dump] {} cachedRect+856 x={} y={} w={} h={}", name,
              cached.origin.x, cached.origin.y, cached.size.width, cached.size.height);
    auto const& r = p->getObjectRect();
    log::info("[dump] {} getObjectRect() x={} y={} w={} h={}", name,
              r.origin.x, r.origin.y, r.size.width, r.size.height);
}

void dumpLayer(PlayLayer* pl) {
    auto const base = geode::base::get();
    auto const vt = *reinterpret_cast<uintptr_t* const*>(pl);
    for (int off : {1016, 1024, 1040, 1048, 1064, 1120, 1128, 1264, 1272, 1280, 1360, 1400}) {
        // Printed as IDA addresses (image base 0x140000000) so they can be opened with G.
        log::info("[dump] PlayLayer vtable +{} = 0x{:X}", off, vt[off / 8] - base + 0x140000000ull);
    }
    log::info("[dump] layer sectionScale+13984/13988={}/{} levelTop+13992={} corridor+776/748={}/{} zoom+424={}",
              rd<float>(pl, 13984), rd<float>(pl, 13988), rd<float>(pl, 13992),
              rd<float>(pl, 776), rd<float>(pl, 748), rd<float>(pl, 424));
    log::info("[dump] layer flags 785/786/2144/12444/12446/2182/14233={}/{}/{}/{}/{}/{}/{} timeWarp+816={}",
              (int)rd<uint8_t>(pl, 785), (int)rd<uint8_t>(pl, 786), (int)rd<uint8_t>(pl, 2144),
              (int)rd<uint8_t>(pl, 12444), (int)rd<uint8_t>(pl, 12446), (int)rd<uint8_t>(pl, 2182),
              (int)rd<uint8_t>(pl, 14233), rd<float>(pl, 816));
}

// ---- trace: player 1 after every physics step, for the first 2400 steps of each attempt ----
int g_traceStep = -1;               // -1 = not tracing
constexpr int kTraceSteps = 2400;   // 10 s at 240 TPS

void dumpRuntimeRects(PlayerObject* p) {
    // vtable +1168 = 0x140197850 (cached rect). (+1160 takes the two multipliers in float
    // registers, so calling it without them gave a 0x0 rect in v0.2.2 - not used any more.)
    using RectRef = CCRect const* (*)(void*);
    auto vt = *reinterpret_cast<void* const* const*>(p);
    auto cached = reinterpret_cast<RectRef>(vt[1168 / 8])(p);
    log::info("[dump] step {} rect+1168 x={} y={} w={} h={} | size+2736={} +764={}",
              g_traceStep, cached->origin.x, cached->origin.y, cached->size.width, cached->size.height,
              rd<float>(p, 2736), rd<float>(p, 764));
}

void tracePlayer(PlayerObject* p, float dt) {
    // +2704 is only copied from the node at the end of each frame, so it lags behind
    // mid-frame. nx/ny is the live node position the physics actually moves.
    auto const node = p->getPosition();
    log::info("[trace] s={} dt={} x={} y={} nx={} ny={} vy={} g={} g2={} dead={} mode={}{}{}{}{}{}{}{} t={}",
              g_traceStep, dt, rd<float>(p, 2704), rd<float>(p, 2708), node.x, node.y, rd<double>(p, 2464),
              (int)rd<uint8_t>(p, 2497), (int)rd<uint8_t>(p, 2572), (int)rd<uint8_t>(p, 2496),
              (int)rd<uint8_t>(p, 2489), (int)rd<uint8_t>(p, 2490), (int)rd<uint8_t>(p, 2491),
              (int)rd<uint8_t>(p, 2492), (int)rd<uint8_t>(p, 2493), (int)rd<uint8_t>(p, 2494),
              (int)rd<uint8_t>(p, 2500), (int)rd<uint8_t>(p, 2495), rd<double>(p, 2720));
}

bool pfIsPlayer1(PlayerObject* p) {   // not "isPlayer1": PlayerObject has its own member with that name
    auto pl = PlayLayer::get();
    return pl && p == pl->m_player1;
}

} // namespace

class $modify(PFBaseLayer, GJBaseGameLayer) {
    int checkCollisions(PlayerObject* p, float dt, bool ignoreDamage) {
        int r = GJBaseGameLayer::checkCollisions(p, dt, ignoreDamage);
        pfmod::verifyAfterCollisions(p, dt);
        if (g_traceStep >= 0 && pfIsPlayer1(p)) {
            ++g_traceStep;
            tracePlayer(p, dt);
            if (g_traceStep == 1 || g_traceStep == 120) dumpRuntimeRects(p);
            if (g_traceStep >= kTraceSteps) { log::info("[trace] end"); g_traceStep = -1; }
        }
        return r;
    }
};

class $modify(PFPlayer, PlayerObject) {
    // Pads: the strength (bumpMod) is passed as a float the pseudocode doesn't show.
    void bumpPlayer(float bumpMod, int objectType, bool noEffects, GameObject* object) {
        if (pfIsPlayer1(this))
            log::info("[pad] bumpPlayer s={} bumpMod={} type={} objectId={}", g_traceStep, bumpMod, objectType,
                      object ? object->m_objectID : -1);
        PlayerObject::bumpPlayer(bumpMod, objectType, noEffects, object);
    }
    void propellPlayer(float yVelocity, bool noEffects, int objectType) {
        if (pfIsPlayer1(this))
            log::info("[pad] propellPlayer s={} yVelocity={} type={}", g_traceStep, yVelocity, objectType);
        PlayerObject::propellPlayer(yVelocity, noEffects, objectType);
    }
    // Dash orbs: direction worked out from the orb's rotation.
    void startDashing(DashRingObject* ring) {
        PlayerObject::startDashing(ring);
        if (pfIsPlayer1(this))
            log::info("[dash] s={} dashX={} dashY={} angle={} ringRotation={}", g_traceStep,
                      rd<double>(this, 1392), rd<double>(this, 1400), rd<double>(this, 1408),
                      ring ? static_cast<GameObject*>(ring)->getObjectRotation() : 0.f);
    }

    bool pushButton(PlayerButton b) {
        if (g_traceStep >= 0 && pfIsPlayer1(this))
            log::info("[trace] input s={} press {}", g_traceStep, (int)b);
        pfmod::verifyInput(this, (int)b, true);
        return PlayerObject::pushButton(b);
    }
    bool releaseButton(PlayerButton b) {
        if (g_traceStep >= 0 && pfIsPlayer1(this))
            log::info("[trace] input s={} release {}", g_traceStep, (int)b);
        pfmod::verifyInput(this, (int)b, false);
        return PlayerObject::releaseButton(b);
    }
};

class $modify(PFPlayLayer, PlayLayer) {
    struct Fields {
        bool dumped = false;
    };

    void resetLevel() {
        PlayLayer::resetLevel();
        g_traceStep = 0;                                   // trace every attempt
        auto p1 = m_player1;
        log::info("[trace] start x={} y={} vy={} g={} upside={} speed={}",
                  rd<float>(p1, 2704), rd<float>(p1, 2708), rd<double>(p1, 2464),
                  (int)rd<uint8_t>(p1, 2497), (int)rd<uint8_t>(p1, 2495), rd<float>(p1, 2548));
        pfmod::verifyStart(this);
        if (m_fields->dumped) return;
        m_fields->dumped = true;
        log::info("[dump] ---- Pathfinder dump (GD 2.2081) ----");
        dumpLayer(this);
        dumpPlayer("p1", m_player1);
        dumpPlayer("p2", m_player2);
    }
};
