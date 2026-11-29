// Game side of Tickpath: the pause menu button, playback and logging.
#include "../sim/Macro.hpp"
#include "../sim/Search.hpp"
#include "LevelReader.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

using namespace geode::prelude;

namespace {

constexpr int kJumpButton = static_cast<int>(PlayerButton::Jump);
constexpr int kHoldTicks = 2;
constexpr double kDivergeUnits = 1.5;
constexpr int kSpeedCheckSteps = 240;
constexpr int kJumpWaitTicks = 30;  // give up looking for a pressed jump after this

struct Bot {
    bool armed = false;
    bool used = false;  // once true, progress stays unsaved until the level is left
    bool holding = false;
    bool reportedDivergence = false;
    bool reportedDeath = false;
    int releaseTick = 0;
    int offset = 0;
    // Input delay check: when each press actually turns into a jump in the game.
    bool awaitingJump = false;
    int plannedTick = 0;      // tick the plan wants the jump on
    int pressTick = 0;        // tick the press was sent on
    std::size_t pressNumber = 0;
    double expectedLaunch = 0.0;  // velocity the current click should set
    double prevYvel = 0.0;        // velocity at the previous full tick
    int prevTick = -1;
    double gravity = 0.0;
    // Height check on the first planned jump.
    int peakFrom = -1;        // jump tick
    int peakTo = -1;          // tick the sim lands again
    double simPeak = 0.0;     // sim height above takeoff
    bool peakStarted = false;
    bool reportedPeak = false;
    double takeoffY = 0.0;
    double gamePeak = 0.0;
    int steps = 0;
    std::size_t nextJump = 0;
    double startX = 0.0;
    double dx = 1.0;
    double firstX = 0.0;
    tp::Solution plan;
};

void notify(std::string const& text, NotificationIcon icon) {
    Notification::create(text, icon, 4.f)->show();
}

// Saves a macro in the mod's save folder, named after the level. Returns the file's
// path, or an empty path if it could not be written.
std::filesystem::path saveMacro(GJGameLevel* level, std::string const& macro) {
    std::string name;
    if (level) {
        for (char const c : std::string(level->m_levelName)) {
            auto const u = static_cast<unsigned char>(c);
            bool const keep = u < 128 && (std::isalnum(u) || c == ' ' || c == '-' || c == '_');
            name += keep ? c : '_';
        }
    }
    if (name.empty()) name = "level";

    auto const dir = Mod::get()->getSaveDir();
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    auto const path = dir / (name + ".txt");

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << macro;
    file.close();
    if (!file) return {};
    return path;
}

std::string describePath(std::filesystem::path const& path) {
    try {
        return path.string();
    } catch (...) {  // characters the system code page cannot show
        return path.filename().string();
    }
}

}  // namespace

class $modify(TickpathPlayLayer, PlayLayer) {
    struct Fields {
        Bot bot;
    };

    void releaseJump() {
        if (!m_fields->bot.holding) return;
        m_fields->bot.holding = false;
        this->handleButton(false, kJumpButton, true);
    }

    void resetLevel() {
        if (m_fields->bot.used) m_isTestMode = true;
        this->releaseJump();
        PlayLayer::resetLevel();

        auto& bot = m_fields->bot;
        bot.nextJump = 0;
        bot.steps = 0;
        bot.reportedDivergence = false;
        bot.reportedDeath = false;
        bot.peakStarted = false;
        bot.reportedPeak = false;
        bot.awaitingJump = false;
        bot.prevTick = -1;
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& bot = m_fields->bot;
        if (bot.armed && !bot.reportedDeath && player == m_player1 &&
            object != m_anticheatSpike) {
            bot.reportedDeath = true;
            log::warn("died at x={:.2f} y={:.3f}, touching object ID {}",
                      player->m_position.x, player->m_position.y,
                      object ? object->m_objectID : -1);
        }
        if (bot.used) m_isTestMode = true;
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        if (m_fields->bot.used) m_isTestMode = true;
        PlayLayer::levelComplete();
    }

    // Called before each physics step.
    void driveBot(bool isHalfTick) {
        auto& bot = m_fields->bot;
        if (!bot.armed || m_isPracticeMode || !m_player1 || m_player1->m_isDead) return;

        double const x = m_player1->m_position.x;
        double const y = m_player1->m_position.y;
        // The plan is indexed by position, so extra or skipped calls do not shift it.
        int const tick = static_cast<int>(std::lround((x - bot.startX) / bot.dx));

        if (bot.holding && tick >= bot.releaseTick) this->releaseJump();

        auto const& jumps = bot.plan.jumps;
        if (bot.nextJump < jumps.size() && tick >= jumps[bot.nextJump] + bot.offset) {
            this->releaseJump();
            bot.holding = true;
            bot.releaseTick = tick + kHoldTicks;
            bot.awaitingJump = true;
            bot.plannedTick = jumps[bot.nextJump];
            bot.pressTick = tick;
            bot.pressNumber = bot.nextJump + 1;
            // The velocity the click should set: the sim's velocity after that tick,
            // before gravity. Negative for a black orb.
            auto const after = static_cast<std::size_t>(bot.plannedTick + 1);
            bot.expectedLaunch = after < bot.plan.path.size()
                                     ? bot.plan.path[after].vy + bot.gravity
                                     : 0.0;
            ++bot.nextJump;
            this->handleButton(true, kJumpButton, true);
        }

        if (isHalfTick) return;

        double const yvel = m_player1->m_yVelocity;
        if (bot.awaitingJump && bot.prevTick >= 0) {
            // Between samples, only gravity should change the velocity. A bigger change
            // means the click fired: a jump or orb launch up, or a black orb down.
            // Landing also raises the velocity, but only to about 0, so it is excluded.
            double const gravityOnly = bot.prevYvel - (tick - bot.prevTick) * bot.gravity;
            bool const launchedUp = yvel > 1.0 && yvel > gravityOnly + 1.0;
            bool const launchedDown = yvel < gravityOnly - 1.0;
            if (launchedUp || launchedDown) {
                int launched = bot.prevTick;  // somewhere after the previous sample
                if (launchedUp && bot.expectedLaunch > 0.0) {
                    // Gravity has run once per tick since the launch, so the velocity
                    // tells how many ticks ago that was, even if some calls were skipped.
                    launched = tick - static_cast<int>(std::lround(
                                          (bot.expectedLaunch - yvel) / bot.gravity));
                }
                bot.awaitingJump = false;
                log::info(
                    "click {}: planned tick {}, pressed at {}, game launched at {} "
                    "({} ticks after the press, {:+} from the plan), velocity {:.4f}",
                    bot.pressNumber, bot.plannedTick, bot.pressTick, launched,
                    launched - bot.pressTick, launched - bot.plannedTick, yvel);
            } else if (tick > bot.pressTick + kJumpWaitTicks) {
                bot.awaitingJump = false;
                log::warn("click {}: pressed at tick {}, but no launch within {} ticks",
                          bot.pressNumber, bot.pressTick, kJumpWaitTicks);
            }
        }
        bot.prevYvel = yvel;
        bot.prevTick = tick;

        auto const& path = bot.plan.path;
        if (!bot.reportedDivergence && tick >= 0 &&
            static_cast<std::size_t>(tick) < path.size()) {
            auto const& expected = path[static_cast<std::size_t>(tick)];
            if (std::abs(y - expected.y) > kDivergeUnits) {
                bot.reportedDivergence = true;
                log::warn(
                    "diverged at tick {}: x={:.2f}, game y={:.3f} yvel={:.4f}, "
                    "sim y={:.3f} yvel={:.4f}",
                    tick, x, y, m_player1->m_yVelocity, expected.y, expected.vy);
            }
        }

        if (!bot.reportedPeak && bot.peakFrom >= 0) {
            int const from = bot.peakFrom + bot.offset;
            int const to = bot.peakTo + bot.offset;
            if (tick >= from && tick <= to) {
                if (!bot.peakStarted) {
                    bot.peakStarted = true;
                    bot.takeoffY = y;  // the press is sent before this tick's step
                    bot.gamePeak = y;
                }
                bot.gamePeak = std::max(bot.gamePeak, y);
            } else if (tick > to && bot.peakStarted) {
                bot.reportedPeak = true;
                log::info(
                    "first jump peaked {:.2f} units above takeoff, sim expects {:.2f}",
                    bot.gamePeak - bot.takeoffY, bot.simPeak);
            }
        }

        if (bot.steps == 0) {
            bot.firstX = x;
        } else if (bot.steps == kSpeedCheckSteps) {
            log::info("moved {:.3f} units in {} steps, sim expects {:.3f}",
                      x - bot.firstX, kSpeedCheckSteps, kSpeedCheckSteps * bot.dx);
        }
        ++bot.steps;
    }

    void toggleBot() {
        auto& bot = m_fields->bot;
        if (bot.armed) {
            this->releaseJump();
            bot.armed = false;
            notify("Tickpath off. Leave the level before playing for real.",
                   NotificationIcon::Info);
            return;
        }
        if (m_isPracticeMode) {
            notify("Turn practice mode off first.", NotificationIcon::Warning);
            return;
        }

        this->resetLevel();
        auto data = tp::readLevel(this);
        if (!data.problems.empty()) {
            for (auto const& problem : data.problems) log::warn("unsupported: {}", problem);
            notify(fmt::format("Unsupported: {} ({} problems, see log)",
                               data.problems.front(), data.problems.size()),
                   NotificationIcon::Error);
            return;
        }

        tp::Physics const physics;
        // The input delay may depend on the frame rate, so log the frame rate cap.
        double const interval = CCDirector::get()->getAnimationInterval();
        log::info("frame rate cap {:.0f} fps", interval > 0.0 ? 1.0 / interval : 0.0);
        double const startX = m_player1->m_position.x;
        double const startY = m_player1->m_position.y;
        int counts[4] = {};  // by tp::Kind
        for (auto const& object : data.objects) ++counts[static_cast<int>(object.kind)];
        log::info("start x={:.3f} y={:.3f}, {} blocks, {} hazards, {} pads, {} orbs", startX,
                  startY, counts[0], counts[1], counts[2], counts[3]);
        if (std::abs(startY - (physics.floorY + physics.halfSize)) > 1.0) {
            notify("The cube must start on the ground.", NotificationIcon::Error);
            return;
        }

        tp::World const world(std::move(data.objects), startX, startY, physics);
        auto const began = std::chrono::steady_clock::now();
        auto plan = tp::solve(world);
        auto const ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - began)
                            .count();
        log::info("search: solved={} margin={} jumps={} states={} time={}ms",
                  plan.solved, plan.margin, plan.jumps.size(), plan.states, ms);

        if (!plan.solved) {
            double const percent = 100.0 * plan.furthestTick / world.goalTick();
            notify(fmt::format("{}. Furthest x={:.0f} ({:.0f}% of the way)",
                               plan.outOfBudget ? "Search limit hit" : "No path found",
                               world.xAt(plan.furthestTick), percent),
                   NotificationIcon::Error);
            return;
        }

        // The macro's frames are the sim's ticks: tick 0 is the start of the attempt.
        int const frameOffset =
            static_cast<int>(Mod::get()->getSettingValue<int64_t>("macro-frame-offset"));
        auto const macroPath = saveMacro(
            m_level, tp::makeMacro(plan.jumps, static_cast<int>(physics.ticksPerSecond), 1,
                                   frameOffset));
        if (macroPath.empty()) {
            log::error("could not write the macro file");
        } else {
            log::info("macro saved to {} (frame offset {})", describePath(macroPath),
                      frameOffset);
        }
        std::string const saved =
            macroPath.empty()
                ? std::string("Macro not saved, see log")
                : fmt::format("Macro saved as {}", describePath(macroPath.filename()));

        if (!Mod::get()->getSettingValue<bool>("play-in-game")) {
            notify(fmt::format("Path found. {}.", saved),
                   macroPath.empty() ? NotificationIcon::Error : NotificationIcon::Success);
            return;
        }

        bot.armed = true;
        bot.used = true;
        bot.startX = startX;
        bot.dx = physics.dx();
        bot.gravity = physics.gravity;
        bot.offset = static_cast<int>(Mod::get()->getSettingValue<int64_t>("input-offset"));
        bot.plan = std::move(plan);

        bot.peakFrom = -1;
        auto const& path = bot.plan.path;
        if (!bot.plan.jumps.empty()) {
            auto const from = static_cast<std::size_t>(bot.plan.jumps.front());
            double peak = path[from].y;
            for (auto t = from + 1; t < path.size(); ++t) {
                peak = std::max(peak, path[t].y);
                if (path[t].onGround) {
                    bot.peakFrom = static_cast<int>(from);
                    bot.peakTo = static_cast<int>(t);
                    bot.simPeak = peak - path[from].y;
                    break;
                }
            }
        }

        this->resetLevel();
        notify(fmt::format("Path found. {}. Don't touch the controls.", saved),
               NotificationIcon::Success);
    }
};

class $modify(TickpathGameLayer, GJBaseGameLayer) {
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto* play = PlayLayer::get();
        if (play && static_cast<GJBaseGameLayer*>(play) == this) {
            static_cast<TickpathPlayLayer*>(play)->driveBot(isHalfTick);
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};

class $modify(TickpathPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto* sprite = ButtonSprite::create("Tickpath");
        sprite->setScale(0.5f);
        auto* button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(TickpathPauseLayer::onTickpath));

        auto* menu = CCMenu::create();
        menu->addChild(button);
        auto const size = CCDirector::get()->getWinSize();
        menu->setPosition({size.width - 55.f, 22.f});
        menu->setID("tickpath-menu"_spr);
        this->addChild(menu);
    }

    void onTickpath(CCObject*) {
        auto* play = PlayLayer::get();
        if (!play) return;
        this->onResume(nullptr);  // closes this menu; don't use `this` afterwards
        static_cast<TickpathPlayLayer*>(play)->toggleBot();
    }
};
