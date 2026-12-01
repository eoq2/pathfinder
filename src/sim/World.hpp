// World.hpp - the level-wide state of our simulator (what GJBaseGameLayer holds in GD).
#pragma once
#include "Player.hpp"
#include "ObjPhysics.hpp"
#include <vector>
#include <map>
#include <unordered_map>
#include <algorithm>

namespace pf {

enum class Input : int { None = 0, Press = 1, Release = 2 };

struct World {
    // ---- stepping --------------------------------------------------------------
    int tps = 240;                       // TPS Bypass (240..90000)
    double levelTime = 0.0;              // +968
    // When >= 0, the next step uses this level time instead of adding 1/tps (verify mode: the
    // game adds the real frame time, which is not exactly 1/240). step() resets it to -1.
    double forcedLevelTime = -1.0;
    // One physics step in GD's order (GJBaseGameLayer::update 0x140237850, inner loop).
    void step(Input p1Input, Input p2Input = Input::None);
    // Extra inputs for the next step, applied in order after p1Input / p2Input (the game can
    // process a press and a release in the same step). step() empties them.
    std::vector<Input> queuedP1, queuedP2;

    SimPlayer p1, p2;
    bool isDual = false;                 // +1058 m_gameState.m_isDualMode
    MsvcRand rng;

    // ---- bounds ------------------------------------------------------------
    float levelTopY = 2400.f;            // +13992 (die above this)  TODO real value per level
    bool isPlatformerLevel = false;      // +12446 (clamp x >= -30 instead of dying)
    bool noPortalBounds = false;         // +785   (skips the ship/ufo/ball corridor)
    float prevMaxPortalY = 390.f;        // +1892, stored every step after collisions

    // ---- the corridor (ship/ufo/wave/swing/ball/spider/dual) --------------------------
    int currentGroundMode = 6;           // +1344
    float groundCenterY = 240.f;         // +776 (corridor centre)
    float groundHeight = 300.f;          // +748
    float groundPortalY = 0.f;           // +744
    bool corridorActive = false;         // +784
    bool noGridSnap = false;             // +786 (portal option)
    float cameraOffsetY436 = 0.f;        // +436 (m_gameState)
    float flag572 = 0.f;                 // +572: when set, bounds come from two ground objects (+4112/+4120)  TODO
    bool flag672 = false;                // +672
    SimObject* dualPortal = nullptr;     // +1032
    SimObject* defaultPortal = nullptr;  // +12680
    float getGroundHeightForMode(int type);                        // 0x140211D50
    void animateInDualGroundNew(SimObject* portal, float height, bool instant); // 0x140213370
    float getMinPortalY();                                         // 0x140213690
    float getMaxPortalY();                                         // 0x140213770
    float cameraZoom = 1.f;              // +424 m_gameState (zoom)
    float targetCameraZoom = 1.f;        // +428

    // ---- sections (object lookup grid) ----------------------------------------
    float sectionScaleX = 1.f / 100.f;   // +13984 (1 / section width)   TODO confirm
    float sectionScaleY = 1.f / 100.f;   // +13988

    // Returns 1 if the player died this step. Port of GJBaseGameLayer::checkCollisions 0x1402137F0.
    int checkCollisions(SimPlayer& p, float dt, bool ignoreDamage);
    void destroyPlayer(SimPlayer& p, int objectId);   // PlayLayer::destroyPlayer (vtable +1128)
    bool p1Died = false, p2Died = false;

    // ---- objects -------------------------------------------------------------
    std::vector<SimObject> objects;      // every object in the level
    std::vector<SimObject*> solids;      // +12704 (count +12692), filled by collisionCheckObjects
    std::vector<SimObject*> hazards;     // +12736 (count +12728)
    int activePlayerFilter = 0;          // +828
    bool flag12444 = false;              // +12444 (part of ignoreDamage; skips mirror portals)
    bool flag2144 = false;               // +2144 (disables dual-mode gravity mirroring)
    bool levelSetting340 = false;        // level settings (+3504) byte +340 (same)
    bool circleDistanceMode463 = false;  // level settings (+3504) byte +463: circle hitboxes use plain distance
    int stepCounter = 0;                 // +992 (2 per full step, 1 per half step)
    std::map<std::pair<int,int>, int> activationContact; // +1264 (object uid, player uid) -> step
    SimObject* currentModePortal = nullptr; // +1024

    // Re-point the players at this world (call after creating or copying a World: save states copy it).
    void link() {
        p1.world = this; p2.world = this; p1.playerIndex = 0; p2.playerIndex = 1;
        if (!p1.uniqueId) p1.uniqueId = 1;
        if (!p2.uniqueId) p2.uniqueId = 2;
    }
    SimObject* findObject(int uniqueId) {
        if (uniqueId == 0) return nullptr;
        if (!uidIndex.empty()) {
            auto it = uidIndex.find(uniqueId);
            return it == uidIndex.end() ? nullptr : &objects[it->second];
        }
        for (SimObject& o : objects) if (o.uniqueId == uniqueId) return &o;
        return nullptr;
    }
    // ---- loaded levels ------------------------------------------------------------
    // The game's collision grid (+13744 sections, +13912 counts): sections[x][y] = object
    // indices in the game's order. Empty = small test worlds, gathered by position instead.
    std::vector<std::vector<std::vector<int>>> sections;
    std::vector<int> extraCheck;         // +13792 (count +13816): checked every step after the grid
    std::unordered_map<int, int> uidIndex; // unique id -> index in objects
    // The game sorts a section by unique id (comparator 0x140205210) before using it.
    void sortSections() {
        for (auto& col : sections)
            for (auto& sec : col)
                std::sort(sec.begin(), sec.end(),
                          [this](int a, int b) { return objects[a].uniqueId < objects[b].uniqueId; });
    }
    void indexObjects() {
        uidIndex.clear();
        for (int i = 0; i < (int)objects.size(); ++i) uidIndex[objects[i].uniqueId] = i;
    }
    bool isHalfTick = false;             // +14232
    void destroyObject(SimObject& o);    // GJBaseGameLayer::destroyObject 0x140216090 (breakable blocks)
    void updateDualGround(SimPlayer& p, int mode, bool instant); // 0x140213180

    // Port of GJBaseGameLayer::collisionCheckObjects 0x140214960 (ObjPhysics.cpp).
    void collisionCheckObjects(SimPlayer& p, std::vector<SimObject*>& objs);

    // Called from collisionCheckObjects; ported as their pseudocode arrives.
    bool canBeActivatedByPlayer(SimPlayer& p, SimObject& o);
    void flipGravity(SimPlayer& p, bool flip, bool noEffects);
    void playerWillSwitchMode(SimPlayer& p, SimObject& o);
    void switchToMode(SimPlayer& p, SimObject& o);
    void bumpPlayer(SimPlayer& p, SimObject& o);
    void playerTouchedRing(SimPlayer& p, SimObject& o);
    void togglePlayerScale(SimPlayer& p, bool mini, bool noEffects);
    void playerTouchedTrigger(SimPlayer& p, SimObject& o);
    void toggleDualMode(SimObject* portal, bool dual, SimPlayer* touching, bool noReset = false);
    void activatePlayerControlTrigger(SimObject& o);   // 0x1402174E0
    void triggerObject(SimObject& o, int playerUid);   // EffectGameObject::triggerObject 0x1404A5F30 (player parts)
    float pendingSpeed = 0.f;            // +1256 speed portal value, applied at the start of the next step
    bool pendingSpeedNoEffects = false;  // +1260
    std::map<std::pair<int,int>, bool> triggerActivated; // effect manager (+2384) map at +1368
    void collidedWithSlope(SimPlayer& p, SimObject& o);   // case 0x19 (Slope.cpp)
    void slopeBookkeeping(SimPlayer& p);                   // checkCollisions lines 137-153
    void addSlopeContact(SimPlayer& p, SimObject& o);      // player +1760 map
    float stepDt = 0.25f;                                  // dt of the current checkCollisions
    void teleportPlayer(SimObject& o, SimPlayer& p);
    unsigned long long teleportRand = 0; // qword_1406C2EF8: separate 64-bit LCG used for random teleport exits
    void calculateForceToTarget(SimObject& o, SimPlayer& p, float& fx, float& fy);
    bool playerCircleCollision(SimPlayer& p, SimObject& o);
};

} // namespace pf
