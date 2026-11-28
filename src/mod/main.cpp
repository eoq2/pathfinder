// Game side of Tickpath: the pause menu button, playback and logging.
#include "../sim/Search.hpp"
#include "LevelReader.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

using namespace geode::prelude;

namespace {

constexpr int kJumpButton = static_cast<int>(PlayerButton::Jump);
constexpr int kHoldTicks = 2;
constexpr double kDivergeUnits = 1.5;
constexpr int kSpeedCheckSteps = 240;

struct Bot {
    bool armed = false;
    bool used = false;  // once true, progress stays unsaved until the level is left
    bool holding = false;
    bool reportedDivergence = false;
    bool reportedDeath = false;
    int releaseTick = 0;
    int offset = 0;
    // Height check on the first planned jump, to tell which positionStep is right.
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
            ++bot.nextJump;
            this->handleButton(true, kJumpButton, true);
        }

        if (isHalfTick) return;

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
                    "first jump peaked {:.2f} units above takeoff, sim expects {:.2f}. "
                    "About 71 fits vertical step 0.25, about 64 fits 0.225",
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

        tp::Physics physics;
        if (Mod::get()->getSettingValue<bool>("legacy-vertical-step")) {
            physics.positionStep = tp::kLegacyPositionStep;
        }
        log::info("vertical step {}", physics.positionStep);
        double const startX = m_player1->m_position.x;
        double const startY = m_player1->m_position.y;
        log::info("start x={:.3f} y={:.3f}, {} objects", startX, startY, data.objects.size());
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

        bot.armed = true;
        bot.used = true;
        bot.startX = startX;
        bot.dx = physics.dx();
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
        notify("Path found. Don't touch the controls.", NotificationIcon::Success);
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
