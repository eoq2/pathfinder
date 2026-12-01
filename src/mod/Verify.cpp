// Verify.cpp - runs our simulator beside the real game (see Verify.hpp).
//
// At every attempt start the level's objects, the game's collision grid and both players
// are copied into a pf::World. Each time the game finishes player 1's collisions for a
// step, the world takes the same step with the same clicks, and the two players are
// compared. The first difference is logged as "[verify] DIFF ..." with every player field
// that differs and the objects around the player; then verifying stops until the next
// attempt. A clean run logs "[verify] ... matched".
//
// Reads use the offsets documented in src/sim (Player.hpp via PlayerSync.inc,
// ObjPhysics.hpp, World.hpp). Fields of subclasses are only read after a typeinfo_cast.
#include "Verify.hpp"
#include "../sim/World.hpp"

#include <Geode/Geode.hpp>
#include <cmath>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "PlayerSync.inc"

using namespace geode::prelude;

namespace pfmod {
namespace {

template <class T>
T rd(void const* base, size_t off) {
    T v;
    std::memcpy(static_cast<void*>(&v), static_cast<uint8_t const*>(base) + off, sizeof(T));
    return v;
}
bool rdb(void const* base, size_t off) { return rd<uint8_t>(base, off) != 0; }
int uidOf(void const* obj) { return obj ? rd<int>(obj, 924) : 0; }

struct VerifyState {
    std::unique_ptr<pf::World> world;
    std::unordered_map<void const*, int> index;   // GameObject* -> index in world->objects
    bool active = false;
    int step = 0;
    int clicks = 0;
    int attempt = 0;
    bool reported = false;
    bool spinNoted = false;
    bool hiddenNoted = false;
};
VerifyState g;

// ---- objects ---------------------------------------------------------------------------

pf::SimObject readObject(GameObject* o) {
    pf::SimObject s;
    s.uniqueId = o->m_uniqueID;
    s.objectId = o->m_objectID;
    s.type = static_cast<pf::ObjType>(static_cast<int>(o->m_objectType));
    auto const rp = o->getRealPosition();                 // vtable +1192
    s.x = rp.x; s.y = rp.y;
    s.lastX = rd<float>(o, 1232); s.lastY = rd<float>(o, 1236);
    s.width = rd<float>(o, 764); s.height = rd<float>(o, 768);
    s.scaleX = rd<float>(o, 1160); s.scaleY = rd<float>(o, 1164);
    s.absScale = rdb(o, 877);
    s.rotated90 = rdb(o, 912);
    auto const off = o->getBoxOffset();                   // 0x1401A17D0
    s.offX = off.x; s.offY = off.y;
    s.radius = rd<float>(o, 908);
    s.hasOrientedBox = rdb(o, 744);
    s.disabled = rdb(o, 654);
    s.removed = rdb(o, 978);
    s.noEffects = rdb(o, 1052);
    s.flag1302 = rdb(o, 1302);
    s.playerFilter1256 = rd<int>(o, 1256);
    s.flag1301 = rdb(o, 1301);
    s.stick1309 = rdb(o, 1309);
    s.stick1310 = rdb(o, 1310);
    s.material = rd<short>(o, 1022);
    s.iceFlag1305 = rdb(o, 1305);
    s.flag1304 = rdb(o, 1304);
    s.flag1308 = rdb(o, 1308);
    s.flag760 = rdb(o, 760);
    s.rotation = o->getObjectRotation();                  // vtable +1408
    s.flipX = o->isFlipX();
    s.flipY = o->isFlipY();
    s.rotationX = o->getRotationX();
    s.rotationY = o->getRotationY();
    s.rectMulW = rd<float>(o, 916); s.rectMulH = rd<float>(o, 920);
    s.slopeUphill = rdb(o, 1088);
    s.slopeDirection = rd<int>(o, 1092);
    s.slopeIsHazard = rdb(o, 1096);

    if (typeinfo_cast<EffectGameObject*>(o)) {
        s.tpRandomGroup = rd<int>(o, 1480);
        s.touchTriggered = rdb(o, 1488);
        s.touchHold1680 = rdb(o, 1680);
        s.trigPlayer1Only1700 = rdb(o, 1700);
        s.trigPlayer2Only1701 = rdb(o, 1701);
        s.trigPlayerTouching1702 = rdb(o, 1702);
        s.gravityValue1752 = rd<float>(o, 1752);
        s.touchMulti1756 = rdb(o, 1756);
        s.freeMode = rdb(o, 1764);
        s.noGridSnap1776 = rdb(o, 1776);
        s.playerFilterId = rd<int>(o, 1792);
        s.reverses1796 = rdb(o, 1796);
        if (typeinfo_cast<ForceBlockGameObject*>(o)) s.forceBlockId = rd<int>(o, 1872);
        if (typeinfo_cast<PlayerControlGameObject*>(o)) {
            s.pcStopJump = rdb(o, 1856); s.pcStopMove = rdb(o, 1857);
            s.pcStopRot = rdb(o, 1858); s.pcStopSlide = rdb(o, 1859);
        }
        if (typeinfo_cast<RingObject*>(o)) s.exclusiveRing1856 = rdb(o, 1856);
        if (typeinfo_cast<DashRingObject*>(o)) {
            s.dashSpeed1868 = rd<float>(o, 1868);
            s.dashFlag1877 = rdb(o, 1877);
        }
        if (typeinfo_cast<TeleportPortalObject*>(o)) {
            s.targetUid = uidOf(rd<void*>(o, 1864));
            s.tpYOffset = rd<float>(o, 1876);
            s.tpFlag1880 = rdb(o, 1880);
            s.tpOverrideVel = rdb(o, 1881);
            s.tpVelocity = rd<float>(o, 1884);
            s.tpFlag1888 = rdb(o, 1888);
            s.tpArg1900 = rd<int>(o, 1900);
            s.tpKeepOffset = rdb(o, 1904);
            s.tpIgnoreX = rdb(o, 1905);
            s.tpIgnoreY = rdb(o, 1906);
            s.tpGravity = rd<int>(o, 1908);
            s.tpAddVel = rdb(o, 1912);
            s.tpFlag1913 = rdb(o, 1913);
            s.tpSnapGround = rdb(o, 1914);
            s.tpRedirectDash = rdb(o, 1915);
        }
    }
    return s;
}

// Objects the grid shows us mid-attempt are added too, but never past the space reserved at
// the start: the world keeps pointers into `objects`, so it must not reallocate.
int indexOf(GameObject* o) {
    if (!o) return -1;
    auto it = g.index.find(o);
    if (it != g.index.end()) return it->second;
    auto& objs = g.world->objects;
    if (g.active && objs.size() == objs.capacity()) return -1;
    const int i = static_cast<int>(objs.size());
    objs.push_back(readObject(o));
    g.index[o] = i;
    if (g.active) g.world->uidIndex[objs[i].uniqueId] = i;
    return i;
}
pf::SimObject* simObjectFor(void* ptr) {
    if (!ptr) return nullptr;
    auto it = g.index.find(ptr);
    return it == g.index.end() ? nullptr : &g.world->objects[it->second];
}

// The game's collision grid (checkCollisions lines 392-512). Returns false if it looks wrong.
// One section's objects, in the game's current order.
bool readSection(PlayLayer* pl, size_t x, size_t y, std::vector<int>& out) {
    out.clear();
    auto cols = rd<void**>(pl, 13744);
    auto colsEnd = rd<void**>(pl, 13752);
    if (!cols || x >= static_cast<size_t>(colsEnd - cols)) return false;
    void* col = cols[x];
    if (!col) return true;
    auto secs = rd<void**>(col, 0);
    auto secsEnd = rd<void**>(col, 8);
    if (!secs || y >= static_cast<size_t>(secsEnd - secs)) return true;
    void* sec = secs[y];
    if (!sec) return true;
    auto sizes = rd<void**>(pl, 13912);
    if (!sizes || !sizes[x]) return true;
    int const* counts = rd<int const*>(sizes[x], 0);
    if (!counts) return true;
    const int n = counts[y];
    auto objs = rd<GameObject**>(sec, 0);
    for (int i = 0; i < n; ++i) { const int k = indexOf(objs[i]); if (k >= 0) out.push_back(k); }
    return true;
}

void readGrid(PlayLayer* pl, int& dirty) {
    auto& w = *g.world;
    w.sections.clear();
    auto cols = rd<void**>(pl, 13744);
    auto colsEnd = rd<void**>(pl, 13752);
    if (!cols || colsEnd < cols) return;
    const size_t nx = static_cast<size_t>(colsEnd - cols);
    auto flags = rd<void**>(pl, 13960);
    w.sections.resize(nx);
    for (size_t x = 0; x < nx; ++x) {
        void* col = cols[x];
        if (!col) continue;
        auto secs = rd<void**>(col, 0);
        auto secsEnd = rd<void**>(col, 8);
        const size_t ny = secs ? static_cast<size_t>(secsEnd - secs) : 0;
        w.sections[x].resize(ny);
        uint32_t const* bits = (flags && flags[x]) ? rd<uint32_t const*>(flags[x], 0) : nullptr;
        for (size_t y = 0; y < ny; ++y) {
            readSection(pl, x, y, w.sections[x][y]);
            if (bits && (bits[y >> 5] & (1u << (y & 31)))) ++dirty;
        }
    }
    w.extraCheck.clear();
    auto extra = rd<GameObject**>(pl, 13792);
    const int extraCount = rd<int>(pl, 13816);
    for (int i = 0; extra && i < extraCount; ++i) { const int k = indexOf(extra[i]); if (k >= 0) w.extraCheck.push_back(k); }
}

// ---- players ---------------------------------------------------------------------------

template <class T>
void readField(void const* p, size_t off, bool ptr, T& out) {
    if constexpr (std::is_same_v<T, bool>) out = rdb(p, off);
    else if constexpr (std::is_same_v<T, int>) out = ptr ? uidOf(rd<void*>(p, off)) : rd<int>(p, off);
    else out = rd<T>(p, off);
}

void readPlayer(PlayerObject* p, pf::SimPlayer& s) {
#define PF_READ(T, name, off, ptr) readField<T>(p, off, ptr != 0, s.name);
    PF_PLAYER_FIELDS(PF_READ)
#undef PF_READ
    auto const node = p->getPosition();                   // the live position (+2704 lags)
    s.x = node.x; s.y = node.y;
    s.rotation = p->getRotation();
}

template <class T>
std::string str(T v) {
    std::ostringstream o;
    o.precision(17);
    if constexpr (std::is_same_v<T, bool>) o << (v ? 1 : 0); else o << v;
    return o.str();
}

// Fields that differ for reasons that don't affect physics (random numbers for the anti-cheat,
// the visual follow trail, a counter the game ticks once more at the start of an attempt).
bool isNoise(char const* name) {
    // prevPos / prevRotation: the game sets them later in the same step, after this check runs.
    static char const* const noise[] = { "anticheatSum", "anticheatRand", "anticheatGround", "followIndex",
                                         "followAccum", "reverseRelated", "prevPosX", "prevPosY", "prevRotation" };
    for (auto n : noise) if (std::strcmp(n, name) == 0) return true;
    return false;
}

// Every documented field that differs (x/y use the live node position), noise left out.
std::vector<std::string> differences(PlayerObject* p, pf::SimPlayer const& s) {
    pf::SimPlayer gp = s;
    readPlayer(p, gp);
    std::vector<std::string> out;
#define PF_CMP(T, name, off, ptr) \
    if (gp.name != s.name && !isNoise(#name)) out.push_back(std::string(#name) + "(+" #off ") game=" + str(gp.name) + " sim=" + str(s.name));
    PF_PLAYER_FIELDS(PF_CMP)
#undef PF_CMP
    return out;
}

// The values a match is judged on.
std::vector<std::string> keyDifferences(PlayerObject* p, pf::SimPlayer const& s) {
    std::vector<std::string> out;
    auto const node = p->getPosition();
    auto chk = [&](char const* n, auto game, auto sim) {
        if (game != sim) out.push_back(std::string(n) + " game=" + str(game) + " sim=" + str(sim));
    };
    chk("x", node.x, s.x);
    chk("y", node.y, s.y);
    chk("yVelocity", rd<double>(p, 2464), s.yVelocity);
    chk("isOnGround", rdb(p, 2497), s.isOnGround);
    chk("isDead", rdb(p, 2496), s.isDead);
    chk("isUpsideDown", rdb(p, 2495), s.isUpsideDown);
    chk("isShip", rdb(p, 2489), s.isShip);
    chk("isBird", rdb(p, 2490), s.isBird);
    chk("isBall", rdb(p, 2491), s.isBall);
    chk("isDart", rdb(p, 2492), s.isDart);
    chk("isRobot", rdb(p, 2493), s.isRobot);
    chk("isSpider", rdb(p, 2494), s.isSpider);
    chk("isSwing", rdb(p, 2500), s.isSwing);
    chk("isGoingLeft", rdb(p, 2498), s.isGoingLeft);
    chk("vehicleSize", rd<float>(p, 2544), s.vehicleSize);
    chk("playerSpeed", rd<float>(p, 2548), s.playerSpeed);
    chk("isDashing", rdb(p, 2532), s.isDashing);
    return out;
}

void logNearby(PlayerObject* p) {
    auto const pos = p->getPosition();
    int shown = 0;
    for (auto const& o : g.world->objects) {
        if (o.type == pf::ObjType::Decoration) continue;
        if (std::abs(o.x - pos.x) > 90.f || std::abs(o.y - pos.y) > 90.f) continue;
        auto const r = o.rect();
        log::info("[verify]   near: uid={} id={} type={} pos={},{} rect={},{} {}x{} rot={} obb={} slope={}/{}",
                  o.uniqueId, o.objectId, static_cast<int>(o.type), o.x, o.y, r.x, r.y, r.w, r.h,
                  o.rotation, (int)o.hasOrientedBox, (int)o.slopeUphill, o.slopeDirection);
        if (++shown >= 25) break;
    }
}

void finishAttempt(char const* why) {
    if (g.active && !g.reported)
        log::info("[verify] attempt {}: all {} steps matched ({} clicks) - {}", g.attempt, g.step, g.clicks, why);
    g.active = false;
}

} // namespace

void verifyStart(PlayLayer* pl) {
    finishAttempt("restarted");
    g = VerifyState{ nullptr, {}, false, 0, 0, g.attempt + 1, false, false, false };
    g.world = std::make_unique<pf::World>();
    auto& w = *g.world;
    w.tps = 240;

    // Every object in the level, then the collision grid (which also adds any it is missing).
    int rectMismatch = 0, obb = 0, circles = 0;
    if (auto arr = pl->m_objects) {
        w.objects.reserve(arr->count() + 4096);
        for (auto o : CCArrayExt<GameObject*>(arr)) indexOf(o);
    }
    int dirty = 0;
    readGrid(pl, dirty);
    w.sortSections();                                     // by unique id, like the game (0x140205210)
    w.indexObjects();
    if (auto spike = simObjectFor(pl->m_anticheatSpike)) spike->isAnticheatSpike = true;

    // Check our hitbox maths against the game's own rect (vtable +1168) for every object.
    using RectRef = CCRect const* (*)(void*);
    for (auto const& [ptr, i] : g.index) {
        auto const& s = w.objects[i];
        if (s.type == pf::ObjType::Decoration) continue;
        if (s.hasOrientedBox) ++obb;
        if (s.radius > 0.f) ++circles;
        auto vt = *reinterpret_cast<void* const* const*>(ptr);
        CCRect const* r = reinterpret_cast<RectRef>(vt[1168 / 8])(const_cast<void*>(ptr));
        auto const m = s.rect();
        if (r && (r->origin.x != m.x || r->origin.y != m.y || r->size.width != m.w || r->size.height != m.h)) {
            if (++rectMismatch <= 5)
                log::info("[verify] rect differs: uid={} id={} type={} game={},{} {}x{} sim={},{} {}x{}",
                          s.uniqueId, s.objectId, static_cast<int>(s.type), r->origin.x, r->origin.y,
                          r->size.width, r->size.height, m.x, m.y, m.w, m.h);
        }
    }

    // Level state (offsets: World.hpp).
    w.levelTime = rd<double>(pl, 968);
    w.stepCounter = rd<int>(pl, 992);
    w.isDual = rdb(pl, 1058);
    w.levelTopY = rd<float>(pl, 13992);
    w.isPlatformerLevel = rdb(pl, 12446);
    w.noPortalBounds = rdb(pl, 785);
    w.noGridSnap = rdb(pl, 786);
    w.prevMaxPortalY = rd<float>(pl, 1892);
    w.currentGroundMode = rd<int>(pl, 1344);
    w.groundCenterY = rd<float>(pl, 776);
    w.groundHeight = rd<float>(pl, 748);
    w.groundPortalY = rd<float>(pl, 744);
    w.corridorActive = rdb(pl, 784);
    w.cameraOffsetY436 = rd<float>(pl, 436);
    w.flag572 = rd<float>(pl, 572);
    w.flag672 = rdb(pl, 672);
    w.cameraZoom = rd<float>(pl, 424);
    w.targetCameraZoom = rd<float>(pl, 428);
    w.sectionScaleX = rd<float>(pl, 13984);
    w.sectionScaleY = rd<float>(pl, 13988);
    w.activePlayerFilter = rd<int>(pl, 828);
    w.flag12444 = rdb(pl, 12444);
    w.flag2144 = rdb(pl, 2144);
    w.isHalfTick = rdb(pl, 14232);
    w.pendingSpeed = rd<float>(pl, 1256);
    w.pendingSpeedNoEffects = rdb(pl, 1260);
    if (auto settings = rd<void*>(pl, 3504)) {
        w.levelSetting340 = rdb(settings, 340);
        w.circleDistanceMode463 = rdb(settings, 463);
    }
    w.dualPortal = simObjectFor(rd<void*>(pl, 1032));
    w.defaultPortal = simObjectFor(rd<void*>(pl, 12680));
    w.currentModePortal = simObjectFor(rd<void*>(pl, 1024));

    // Players.
    readPlayer(pl->m_player1, w.p1);
    if (pl->m_player2) readPlayer(pl->m_player2, w.p2);
    w.link();
    w.p1.rng = [](void* c) { return static_cast<pf::MsvcRand*>(c)->next(); };
    w.p1.rngCtx = &w.rng;
    w.p2.rng = w.p1.rng;
    w.p2.rngCtx = &w.rng;

    g.active = true;
    log::info("[verify] attempt {} start: {} objects, grid {} columns ({} sections unsorted in the game, sorted by us), {} extra, "
              "{} rect mismatches, {} rotated boxes (not exact yet), {} circles, player x={} y={} speed={} mode={}{}{}{}{}{}{}",
              g.attempt, w.objects.size(), w.sections.size(), dirty, w.extraCheck.size(), rectMismatch, obb, circles,
              w.p1.x, w.p1.y, w.p1.playerSpeed, (int)w.p1.isShip, (int)w.p1.isBird, (int)w.p1.isBall,
              (int)w.p1.isDart, (int)w.p1.isRobot, (int)w.p1.isSpider, (int)w.p1.isSwing);
}

void verifyInput(PlayerObject* p, int button, bool press) {
    if (!g.active || button != 1) return;
    auto pl = PlayLayer::get();
    if (!pl) return;
    auto in = press ? pf::Input::Press : pf::Input::Release;
    if (p == pl->m_player1) { g.world->queuedP1.push_back(in); if (press) ++g.clicks; }
    else if (p == pl->m_player2) g.world->queuedP2.push_back(in);
}

void verifyAfterCollisions(PlayerObject* p, float dt) {
    if (!g.active) return;
    auto pl = PlayLayer::get();
    if (!pl) return;
    auto& w = *g.world;

    if (p == pl->m_player1) {
        if (dt != 0.25f) {
            log::info("[verify] stopped at step {}: the game took a {} step (Click Between Steps / TPS changes "
                      "aren't simulated yet)", g.step, dt);
            g.active = false;
            return;
        }
        // The spin (Rotation.cpp) still has two guessed numbers. Compare it, log the first
        // difference of the attempt, then use the game's value so the physics checks stay exact.
        const float gr1 = pl->m_player1->getRotation();
        if (!g.spinNoted && w.p1.rotation != gr1) {
            log::info("[verify] spin differs at step {}: game={} sim={} (rotateSpeed game={} sim={}, isRotating game={} sim={})",
                      g.step, gr1, w.p1.rotation, rd<float>(pl->m_player1, 1824), w.p1.rotateSpeed,
                      (int)rdb(pl->m_player1, 1832), (int)w.p1.isRotating);
            g.spinNoted = true;
        }
        w.p1.rotation = gr1;
        if (pl->m_player2) w.p2.rotation = pl->m_player2->getRotation();
        w.forcedLevelTime = rd<double>(pl, 968);              // the game's own time for this step
        w.step(pf::Input::None, pf::Input::None);
        ++g.step;
        // The level's end locks the player (PlayLayer::checkForEnd, not simulated yet).
        if (rdb(pl->m_player1, 2602) && !w.p1.isLocked) {
            log::info("[verify] attempt {}: reached the end of the level after {} steps ({} clicks), all matched",
                      g.attempt, g.step - 1, g.clicks);
            g.reported = true;
            g.active = false;
            return;
        }
    } else if (!(w.isDual && p == pl->m_player2)) {
        return;
    }

    pf::SimPlayer const& s = (p == pl->m_player1) ? w.p1 : w.p2;
    auto key = keyDifferences(p, s);
    if (key.empty() && !g.hiddenNoted && p == pl->m_player1) {
        // A value that differs before position or death does: usually the real cause of a later DIFF.
        auto hidden = differences(p, s);
        if (!hidden.empty()) {
            g.hiddenNoted = true;
            log::info("[verify] first hidden difference, attempt {} step {}:", g.attempt, g.step);
            for (size_t i = 0; i < hidden.size() && i < 12; ++i) log::info("[verify]     {}", hidden[i]);
        }
    }
    if (key.empty()) {
        if (p == pl->m_player1 && s.isDead) {
            log::info("[verify] attempt {}: all {} steps matched, both died on the same step ({} clicks)",
                      g.attempt, g.step, g.clicks);
            g.reported = true;
            g.active = false;
        }
        return;
    }

    log::info("[verify] DIFF attempt {} step {} ({} clicks) player {}:", g.attempt, g.step, g.clicks,
              p == pl->m_player1 ? 1 : 2);
    for (auto const& k : key) log::info("[verify]   {}", k);
    auto all = differences(p, s);
    log::info("[verify]   all differing fields ({}):", all.size());
    for (size_t i = 0; i < all.size() && i < 60; ++i) log::info("[verify]     {}", all[i]);
    logNearby(p);
    g.reported = true;
    g.active = false;
}

} // namespace pfmod
