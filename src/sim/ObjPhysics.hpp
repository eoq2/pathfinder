// ObjPhysics.hpp - level objects and their hitboxes, as GD sees them (2.2081 Windows).
#pragma once
#include <vector>

namespace pf {

// GameObjectType (object +928). Numbers checked against collisionCheckObjects' switch.
enum class ObjType : int {
    Solid = 0, Hazard = 2, InverseGravityPortal = 3, NormalGravityPortal = 4, ShipPortal = 5,
    CubePortal = 6, Decoration = 7, YellowJumpPad = 8, PinkJumpPad = 9, GravityPad = 10,
    YellowJumpRing = 11, PinkJumpRing = 12, GravityRing = 13, InverseMirrorPortal = 14,
    NormalMirrorPortal = 15, BallPortal = 16, RegularSizePortal = 17, MiniSizePortal = 18,
    UfoPortal = 19, Modifier = 20, Breakable = 21, SecretCoin = 22, DualPortal = 23,
    SoloPortal = 24, Slope = 25, WavePortal = 26, RobotPortal = 27, TeleportPortal = 28,
    GreenRing = 29, Collectible = 30, UserCoin = 31, DropRing = 32, SpiderPortal = 33,
    RedJumpPad = 34, RedJumpRing = 35, CustomRing = 36, DashRing = 37, GravityDashRing = 38,
    CollisionObject = 39, Special = 40, SwingPortal = 41, GravityTogglePortal = 42,
    SpiderOrb = 43, SpiderPad = 44, EnterEffectObject = 45, TeleportOrb = 46, AnimatedHazard = 47,
};

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;          // cocos2d::CCRect: origin + size, floats
    float minX() const { return x; }
    float maxX() const { return x + w; }
    float minY() const { return y; }
    float maxY() const { return y + h; }
    // cocos2d-x 2.x CCRect::intersectsRect
    bool intersects(const Rect& o) const {
        return !(maxX() < o.minX() || o.maxX() < minX() || maxY() < o.minY() || o.maxY() < minY());
    }
};

// GameObject::getObjectRect(float, float) 0x1401976C0, written for any object/player.
// Arguments in GD's order: +1160, +1164 (scale), +764, +768 (size), then the +916/+920 multipliers.
inline Rect objectRect(float width, float height, float scaleX, float scaleY, bool absScale,
                       bool rotated90, float offX, float offY, float posX, float posY,
                       float mulW, float mulH) {
    float w, h;
    if (absScale) { h = (height < 0 ? -height : height) * scaleY; w = (width < 0 ? -width : width) * scaleX; }
    else          { h = height * scaleY;                          w = width * scaleX; }
    w = w * mulW;
    h = h * mulH;
    if (rotated90) { const float t = w; w = h; h = t; }
    const float cx = posX + offX, cy = posY + offY;              // CCPoint::operator+
    return Rect{ cx - (float)(w * 0.5f), cy - (float)(h * 0.5f), w, h };
}

// OBB2D (cocos2d-style oriented box, GD 2.2081 layout): corners +320.., axes +384/+392,
// origins (double) +416/+424.
struct OBB2D {
    float cx[4] = {}, cy[4] = {};     // corners
    float ax[2] = {}, ay[2] = {};     // axes, scaled so the box spans [origin, origin + 1]
    double origin[2] = {};
    // OBB2D::calculateWithCenter 0x14006DA80 (+ inline computeAxes).
    void calculateWithCenter(float centerX, float centerY, float width, float height, float angle);
    // OBB2D::overlaps1Way 0x14006E130 (exact).
    bool overlaps1Way(const OBB2D& other) const;
};

struct SimObject {
    int uniqueId = 0;            // +924
    int objectId = 0;            // +1036 (the editor object ID, e.g. 1859)
    ObjType type = ObjType::Solid; // +928
    float x = 0, y = 0;          // real position (vtable +1192)
    float lastX = 0, lastY = 0;  // +1232 position last step (moving objects)
    float width = 30, height = 30; // +764 / +768 base hitbox size
    float scaleX = 1, scaleY = 1;  // +1160 / +1164 scale (negative when flipped; also scales the radius)
    bool absScale = false;       // +877 (use |scale|)
    bool rotated90 = false;      // +912
    float offX = 0, offY = 0;    // getBoxOffset() 0x1401A17D0  TODO port
    float radius = 0;            // +908 (> 0: circle hitbox)
    bool hasOrientedBox = false; // +744 (rotated hitbox, needs the OBB test)
    bool disabled = false;       // +654
    bool removed = false;        // +978 (picked up / destroyed)
    bool noEffects = false;      // +1052
    bool flag1302 = false;       // +1302
    int playerFilter1256 = 0;    // +1256 (==1: only for one player id)
    int playerFilterId = 0;      // +1792
    int forceBlockId = 0;        // +1872 (force blocks with an id push once)
    bool activatedByPlayer = false; // vtable +1376 / +1368 bookkeeping (any player)
    unsigned activatedMask = 0;  // per player (bit = playerIndex)
    bool multiActivate = false;  // vtable +1576(isPlatformer): uses the per-contact map  TODO real rule
    bool flag1301 = false;       // +1301: no top/bottom snapping (passable?)
    bool stick1309 = false;      // +1309: standing on it sets stateBoostX = 2
    bool stick1310 = false;      // +1310: standing on it sets stateBoostY = 2
    short material = 0;          // +1022 ground material (sounds/events)
    bool freeMode = false;       // portal +1764: no corridor bounds
    bool noGridSnap1776 = false; // portal +1776: corridor not snapped to the 30 grid
    bool iceFlag1305 = false;    // +1305: standing on it sets isOnIce
    bool flag1304 = false;       // +1304: don't follow it when it moves away
    bool flag1308 = false;       // +1308: follow it from further away (20 instead of 5 per dt)
    bool reverses1796 = false;   // +1796: pad/orb reverses the player's direction
    bool exclusiveRing1856 = false; // +1856: this orb is used alone on a click, and never auto-used
    bool flag760 = false;        // +760
    bool isAnticheatSpike = false; // GJBaseGameLayer::m_anticheatSpike: touching it never kills
    int lastTouchedStep = 0;     // vtable +1656
    float rotation = 0;          // getObjectRotation (vtable +1408), degrees
    bool flipX = false;          // isFlipX (vtable +1256, +713)
    bool flipY = false;          // isFlipY (vtable +1264, +714)
    float rotationX = 0, rotationY = 0; // CCNode getRotationX/Y (vtable +360/+376): skew

    float rectMulW = 1, rectMulH = 1; // +916 / +920

    // ---- slopes ----
    bool slopeUphill = false;    // +1088 m_slopeUphill
    int  slopeDirection = 0;     // +1092 m_slopeDirection (1,3,5,6: flat top / ceiling-type)
    bool slopeIsHazard = false;  // +1096 m_slopeIsHazard
    double slopeYPos(float x) const;  // GameObject::slopeYPos 0x1401A13B0 (placeholder, Slope.cpp)

    // ---- touch-triggered triggers (playerTouchedTrigger 0x140217F50) ----
    bool touchTriggered = false; // +1488 m_isTouchTriggered
    bool touchMulti1756 = false; // +1756: one activation for all players (player key 0)
    bool touchHold1680 = false;  // +1680: re-arms when the player leaves and touches again (assumed)
    bool trigPlayer1Only1700 = false; // +1700 (P1 option)
    bool trigPlayer2Only1701 = false; // +1701 (P2 option)
    bool trigPlayerTouching1702 = false; // +1702 (PT option: the player that touched it)
    float gravityValue1752 = 1.f; // +1752 gravity trigger value
    bool pcStopJump = false;     // +1856 player control: stop jump
    bool pcStopMove = false;     // +1857 stop move (platformer)
    bool pcStopRot = false;      // +1858 stop rotation
    bool pcStopSlide = false;    // +1859 stop slide
    float dashSpeed1868 = 1.f;   // dash orb +1868 (platformer exit speed)
    bool dashFlag1877 = false;   // dash orb +1877

    // ---- teleport portals / orbs (teleportPlayer 0x14020FDB0) ----
    int  targetUid = 0;          // +1864 linked exit object (unique id here)
    float tpYOffset = 0;         // +1876 exit y offset (= target.y - portal.y when linked)
    int  tpRandomGroup = 0;      // +1480 > 0: pick a random exit from this group  TODO (groups not loaded)
    bool tpFlag1880 = false;     // +1880: layer +1280 = 0.5 (camera?)
    bool tpFlag1888 = false;     // +1888: calls sub_14039FC60(player, +1900)  TODO
    int  tpArg1900 = 0;          // +1900
    bool tpOverrideVel = false;  // +1881: set the player's velocity
    float tpVelocity = 0;        // +1884
    bool tpAddVel = false;       // +1912: add to the velocity instead of setting it
    bool tpKeepOffset = false;   // +1904: keep the player's offset from the portal
    bool tpIgnoreX = false;      // +1905
    bool tpIgnoreY = false;      // +1906
    int  tpGravity = 0;          // +1908: 1 normal, 2 flipped, 3 toggle
    bool tpFlag1913 = false;     // +1913: layer +1888 = {1,1}
    bool tpSnapGround = false;   // +1914: lastGroundedPos = position after the teleport
    bool tpRedirectDash = false; // +1915: turn an active dash  TODO
    // GameObject::getObjectRect2 0x140197850 (the cached rect, vtable +1168): rotated objects
    // (+744) use the bounding box of their oriented box (OBB2D::getBoundingRect 0x14006E270).
    Rect rect() const;
    // GameObject::updateOrientedBox 0x1401A1570: centre = real position + box offset,
    // width = +916 * +764 * +1160, height = +920 * +768 * +1164, angle = -rotation in radians.
    OBB2D orientedBox() const;
};

// Facing helpers (gravity pads), ObjPhysics.cpp
bool objectFacesDown(const SimObject& o);
bool objectFacesLeft(const SimObject& o);

} // namespace pf
