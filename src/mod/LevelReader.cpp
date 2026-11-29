#include "LevelReader.hpp"

#include <cmath>
#include <map>
#include <optional>

using namespace geode::prelude;

namespace tp {

namespace {

// Triggers that only change how the level looks. Every other trigger is refused.
// If a harmless one is reported as unsupported, add its object ID here.
bool isVisualTrigger(int id) {
    switch (id) {
        case 22: case 23: case 24: case 25: case 26: case 27: case 28:  // enter effects
        case 55: case 56: case 57: case 58: case 59:                    // enter effects
        case 29: case 30: case 104: case 105:                           // old color triggers
        case 221: case 717: case 718: case 743: case 744:               // old color triggers
        case 899: case 900: case 915:                                   // color
        case 32: case 33:                                               // trail on/off
        case 1006: case 1007:                                           // pulse, alpha
        case 1520:                                                      // shake
        case 1612: case 1613:                                           // hide/show player
        case 1818: case 1819:                                           // background effect
            return true;
        default:
            return false;
    }
}

struct Launcher {
    Kind kind;
    Color color;
};

// Pads and orbs the simulator handles, by object ID. Blue and green ones flip gravity,
// so they are not here and get refused.
std::optional<Launcher> launcherFor(int id) {
    switch (id) {
        case 35: return Launcher{Kind::Pad, Color::Yellow};
        case 140: return Launcher{Kind::Pad, Color::Pink};
        case 1332: return Launcher{Kind::Pad, Color::Red};
        case 36: return Launcher{Kind::Orb, Color::Yellow};
        case 141: return Launcher{Kind::Orb, Color::Pink};
        case 1333: return Launcher{Kind::Orb, Color::Red};
        case 1330: return Launcher{Kind::Orb, Color::Black};
        default: return std::nullopt;
    }
}

}  // namespace

LevelData readLevel(PlayLayer* layer) {
    LevelData data;

    auto* settings = layer->m_levelSettings;
    auto require = [&](bool ok, char const* problem) {
        if (!ok) data.problems.emplace_back(problem);
    };
    require(!settings->m_platformerMode, "platformer level");
    require(settings->m_startMode == 0, "level does not start as cube");
    require(settings->m_startSpeed == Speed::Normal, "start speed is not normal");
    require(!settings->m_startMini, "level starts mini");
    require(!settings->m_startDual, "level starts in dual");
    require(!settings->m_isFlipped, "level starts upside down");
    require(!settings->m_twoPlayerMode, "two player level");
    require(!settings->m_rotateGameplay, "rotated gameplay");
    require(!settings->m_reverseGameplay, "reversed gameplay");

    std::map<int, int> unsupported;  // object ID -> count

    for (auto* object : CCArrayExt<GameObject*>(layer->m_objects)) {
        // The game adds a hidden spike of its own, which is not part of the level.
        if (!object || object == layer->m_anticheatSpike) continue;

        int const id = object->m_objectID;

        if (object->isTrigger()) {
            if (!isVisualTrigger(id)) ++unsupported[id];
            continue;
        }

        if (auto const launcher = launcherFor(id)) {
            if (object->m_isNoTouch) continue;
            // A pad only pushes up when it sits upright on the floor or a block.
            // Sideways and upside-down pads need gravity changes the sim lacks.
            bool const upright = std::abs(std::remainder(object->getRotation(), 360.f)) <= 0.5f &&
                                 !object->isFlipY();
            if (launcher->kind == Kind::Pad && !upright) {
                ++unsupported[id];
                continue;
            }
            auto const& rect = object->getObjectRect();
            if (rect.size.width <= 0.f || rect.size.height <= 0.f) continue;
            bool multi = false;
            if (auto* enhanced = geode::cast::typeinfo_cast<EnhancedGameObject*>(object)) {
                multi = enhanced->m_isMultiActivate;
            }
            data.objects.push_back({
                {rect.getMinX(), rect.getMinY(), rect.getMaxX(), rect.getMaxY()},
                launcher->kind,
                launcher->color,
                multi,
            });
            continue;
        }

        switch (object->m_objectType) {
            case GameObjectType::Decoration:
            case GameObjectType::SecretCoin:
            case GameObjectType::UserCoin:
            case GameObjectType::EnterEffectObject:
                break;

            case GameObjectType::Modifier:
                if (!isVisualTrigger(id)) ++unsupported[id];
                break;

            case GameObjectType::Solid:
            case GameObjectType::Hazard: {
                if (object->m_isNoTouch) break;
                bool const solid = object->m_objectType == GameObjectType::Solid;
                bool const round = object->m_objectRadius > 0.f;
                bool const tilted =
                    std::abs(std::remainder(object->getRotation(), 90.f)) > 0.5f;
                if (round || tilted || (solid && object->m_isPassable)) {
                    ++unsupported[id];
                    break;
                }
                auto const& rect = object->getObjectRect();
                if (rect.size.width <= 0.f || rect.size.height <= 0.f) break;
                data.objects.push_back({
                    {rect.getMinX(), rect.getMinY(), rect.getMaxX(), rect.getMaxY()},
                    solid ? Kind::Solid : Kind::Hazard,
                });
                break;
            }

            default:
                // Portals, blue and green pads and orbs, slopes and anything unknown.
                ++unsupported[id];
                break;
        }
    }

    for (auto const& [id, count] : unsupported) {
        data.problems.push_back(fmt::format("object ID {} (x{})", id, count));
    }
    return data;
}

}  // namespace tp
