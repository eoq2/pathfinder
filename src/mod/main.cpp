// main.cpp - the Geode side of Pathfinder.
//
// For now it does one thing: when a level starts, it writes the physics values that IDA's
// pseudocode can't show us (defaults, hitbox sizes, vtable entries) to the Geode log, each line
// starting with "[dump]". Copy those lines back so the simulator can use the real numbers.
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <cstring>

using namespace geode::prelude;

namespace {

template <class T>
T rd(void const* base, size_t off) {
    T v;
    std::memcpy(&v, static_cast<uint8_t const*>(base) + off, sizeof(T));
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

} // namespace

class $modify(PFPlayLayer, PlayLayer) {
    struct Fields {
        bool dumped = false;
    };

    void resetLevel() {
        PlayLayer::resetLevel();
        if (m_fields->dumped) return;
        m_fields->dumped = true;
        log::info("[dump] ---- Pathfinder dump (GD 2.2081) ----");
        dumpLayer(this);
        dumpPlayer("p1", m_player1);
        dumpPlayer("p2", m_player2);
    }
};
