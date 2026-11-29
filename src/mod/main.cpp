// Game side of Tickpath: the Pathfinder menu, background search, playback and logging.
#include "../sim/Macro.hpp"
#include "../sim/Search.hpp"
#include "LevelReader.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ProgressBar.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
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
constexpr int kHoldTicks = 1;  // release before the next press, which is >= 2 ticks later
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

std::filesystem::path macroDir() { return Mod::get()->getSaveDir() / "macros"; }
std::filesystem::path exportDir() { return Mod::get()->getConfigDir() / "exports"; }

std::string safeName(GJGameLevel* level) {
    std::string name;
    if (level) {
        for (char const c : std::string(level->m_levelName)) {
            auto const u = static_cast<unsigned char>(c);
            bool const keep = u < 128 && (std::isalnum(u) || c == ' ' || c == '-' || c == '_');
            name += keep ? c : '_';
        }
    }
    if (name.empty()) name = "level";
    return name;
}

// Saves a macro in the mod's macro folder, named after the level. Returns the file's
// path, or an empty path if it could not be written.
std::filesystem::path saveMacro(GJGameLevel* level, std::string const& macro) {
    auto const dir = macroDir();
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    auto const path = dir / (safeName(level) + ".txt");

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

int settingInt(char const* key) {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
}

// A search running on another thread. Shared with that thread, so it stays alive
// until both sides are done with it.
struct SearchJob {
    explicit SearchJob(tp::World w) : world(std::move(w)) {}

    tp::World world;
    std::atomic<bool> cancel{false};
    std::atomic<bool> done{false};
    std::atomic<int> furthestTick{0};
    std::atomic<std::size_t> states{0};

    std::mutex mutex;
    std::vector<tp::State> branch;  // guarded by mutex
    tp::Solution result;            // valid once done
};

}  // namespace

class SearchOverlay;

class $modify(TickpathPlayLayer, PlayLayer) {
    struct Fields {
        Bot bot;
        CCNode* overlay = nullptr;  // child of this layer while a search runs
        std::shared_ptr<SearchJob> job;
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

    bool isSearching() { return m_fields->overlay != nullptr; }

    void stopBot() {
        auto& bot = m_fields->bot;
        if (!bot.armed) return;
        this->releaseJump();
        bot.armed = false;
        notify("Pathfinder off. Leave the level before playing for real.",
               NotificationIcon::Info);
    }

    // Reads the level and starts searching on another thread. `live` draws the search
    // in the level as it runs instead of showing the progress screen.
    void startSearch(bool live);

    // Called on the main thread when the search thread is done.
    void finishSearch(std::shared_ptr<SearchJob> job) {
        m_fields->overlay = nullptr;
        m_fields->job = nullptr;
        auto& bot = m_fields->bot;
        auto plan = std::move(job->result);
        auto const& world = job->world;
        auto const& physics = world.physics();

        log::info("search: solved={} cancelled={} margin={} jumps={} states={}",
                  plan.solved, plan.cancelled, plan.margin, plan.jumps.size(), plan.states);

        this->resetLevel();
        if (plan.cancelled) {
            notify("Search cancelled.", NotificationIcon::Info);
            return;
        }
        if (!plan.solved) {
            double const percent = 100.0 * plan.furthestTick / world.goalTick();
            // Objects around where the search got stuck, so the case can be rebuilt.
            double const stuckX = world.xAt(plan.furthestTick);
            log::warn("stuck at x={:.2f} (tick {}). Objects near it:", stuckX, plan.furthestTick);
            char const* kinds[] = {"solid", "hazard", "pad", "orb"};
            for (auto const& o : world.objects()) {
                if (o.box.maxX < stuckX - 150.0 || o.box.minX > stuckX + 150.0) continue;
                log::warn("  {} color={} multi={} box=({:.2f}, {:.2f}) to ({:.2f}, {:.2f})",
                          kinds[static_cast<int>(o.kind)], static_cast<int>(o.color),
                          o.multiActivate, o.box.minX, o.box.minY, o.box.maxX, o.box.maxY);
            }
            notify(fmt::format("{}. Furthest x={:.0f} ({:.0f}% of the way)",
                               plan.outOfBudget ? "Search limit hit" : "No path found",
                               world.xAt(plan.furthestTick), percent),
                   NotificationIcon::Error);
            return;
        }

        // The macro's frames are the sim's ticks: tick 0 is the start of the attempt.
        int const frameOffset = settingInt("macro-frame-offset");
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
        bot.startX = world.xAt(0);
        bot.dx = physics.dx();
        bot.gravity = physics.gravity;
        bot.offset = settingInt("input-offset");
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

        notify(fmt::format("Path found. {}. Don't touch the controls.", saved),
               NotificationIcon::Success);
    }

    void cancelSearch() {
        if (m_fields->job) m_fields->job->cancel = true;
    }

    void onQuit() {
        this->cancelSearch();
        PlayLayer::onQuit();
    }
};

// Progress screen shown while the search runs. Polls the job every frame and hands
// the result back to the play layer when it is done.
class SearchOverlay : public CCLayer {
public:
    static SearchOverlay* create(std::shared_ptr<SearchJob> job, bool live) {
        auto* ret = new SearchOverlay();
        if (ret->setup(std::move(job), live)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

private:
    std::shared_ptr<SearchJob> m_job;
    bool m_live = false;
    geode::ProgressBar* m_bar = nullptr;
    CCLabelBMFont* m_info = nullptr;
    CCDrawNode* m_draw = nullptr;  // live mode, inside the level's object layer
    CCPoint m_layerPos;

    bool setup(std::shared_ptr<SearchJob> job, bool live) {
        if (!CCLayer::init()) return false;
        m_job = std::move(job);
        m_live = live;
        auto const win = CCDirector::get()->getWinSize();

        if (!live) {
            auto* dim = CCLayerColor::create({0, 0, 0, 255});
            this->addChild(dim);
            auto const image = Mod::get()->getSettingValue<std::filesystem::path>("progress-image");
            std::error_code ec;
            if (!image.empty() && std::filesystem::is_regular_file(image, ec)) {
                if (auto* bg = CCSprite::create(describePath(image).c_str())) {
                    auto const size = bg->getContentSize();
                    if (size.width > 0 && size.height > 0) {
                        // Cover the whole screen, cropping the overflow.
                        bg->setScale(std::max(win.width / size.width, win.height / size.height));
                    }
                    bg->setPosition(win / 2);
                    this->addChild(bg);
                    auto* tint = CCLayerColor::create({0, 0, 0, 110});
                    this->addChild(tint);
                }
            }
            auto* title = CCLabelBMFont::create("Pathfinding...", "goldFont.fnt");
            title->setPosition({win.width / 2, win.height / 2 + 40.f});
            this->addChild(title);
        }

        m_bar = geode::ProgressBar::create(geode::ProgressBarStyle::Level);
        m_bar->setPosition(live ? CCPoint{win.width / 2, win.height - 20.f}
                                : CCPoint{win.width / 2, win.height / 2});
        m_bar->showProgressLabel(true);
        m_bar->setPrecision(1);
        m_bar->updateProgress(0.f);
        this->addChild(m_bar);

        m_info = CCLabelBMFont::create("", "bigFont.fnt");
        m_info->setScale(0.35f);
        m_info->setPosition(live ? CCPoint{win.width / 2, win.height - 38.f}
                                 : CCPoint{win.width / 2, win.height / 2 - 25.f});
        this->addChild(m_info);

        auto* cancelSprite = ButtonSprite::create("Cancel");
        cancelSprite->setScale(0.6f);
        auto* cancel = CCMenuItemSpriteExtra::create(
            cancelSprite, this, menu_selector(SearchOverlay::onCancel));
        auto* menu = CCMenu::create();
        menu->addChild(cancel);
        menu->setPosition(live ? CCPoint{win.width - 45.f, win.height - 20.f}
                               : CCPoint{win.width / 2, win.height / 2 - 60.f});
        this->addChild(menu);

        if (live) {
            if (auto* play = PlayLayer::get(); play && play->m_objectLayer) {
                m_layerPos = play->m_objectLayer->getPosition();
                m_draw = CCDrawNode::create();
                m_draw->setZOrder(9999);
                play->m_objectLayer->addChild(m_draw);
            }
        }

        this->scheduleUpdate();
        return true;
    }

    void onCancel(CCObject*) { m_job->cancel = true; }

    void drawBranch() {
        auto* play = PlayLayer::get();
        if (!m_draw || !play) return;
        std::vector<tp::State> branch;
        {
            std::lock_guard lock(m_job->mutex);
            branch = m_job->branch;
        }
        m_draw->clear();
        if (branch.size() < 2) return;

        auto const& world = m_job->world;
        // At most about 800 segments, so long branches stay cheap to draw.
        std::size_t const stride = std::max<std::size_t>(1, branch.size() / 800);
        CCPoint prev{static_cast<float>(world.xAt(branch[0].tick)),
                     static_cast<float>(branch[0].y)};
        for (std::size_t i = stride; i < branch.size(); i += stride) {
            CCPoint const next{static_cast<float>(world.xAt(branch[i].tick)),
                               static_cast<float>(branch[i].y)};
            m_draw->drawSegment(prev, next, 1.5f, {0.2f, 1.f, 0.4f, 1.f});
            prev = next;
        }
        m_draw->drawDot(prev, 5.f, {1.f, 0.3f, 0.3f, 1.f});

        // Follow the tip of the branch. The game is frozen, so nothing moves it back.
        auto const win = CCDirector::get()->getWinSize();
        float const scale = play->m_objectLayer->getScale();
        play->m_objectLayer->setPositionX(win.width * 0.4f - prev.x * scale);
    }

    void update(float) override {
        int const goal = std::max(1, m_job->world.goalTick());
        float const percent = std::min(100.f, 100.f * m_job->furthestTick.load() / goal);
        m_bar->updateProgress(percent);
        m_info->setString(fmt::format("{} states", m_job->states.load()).c_str());
        if (m_live) this->drawBranch();

        if (!m_job->done.load()) return;
        this->unscheduleUpdate();
        auto job = m_job;
        if (m_draw) {
            m_draw->removeFromParent();
            m_draw = nullptr;
            if (auto* play = PlayLayer::get()) play->m_objectLayer->setPosition(m_layerPos);
        }
        auto* play = PlayLayer::get();
        this->retain();
        this->removeFromParent();
        this->autorelease();  // still alive until the end of this frame
        if (play) static_cast<TickpathPlayLayer*>(play)->finishSearch(std::move(job));
    }
};

void TickpathPlayLayer::startSearch(bool live) {
    if (this->isSearching()) return;
    this->stopBot();
    if (m_isPracticeMode) {
        notify("Turn practice mode off first.", NotificationIcon::Warning);
        return;
    }

    this->resetLevel();
    auto data = tp::readLevel(this);
    if (!data.problems.empty()) {
        for (auto const& problem : data.problems) log::warn("unsupported: {}", problem);
        notify(fmt::format("Unsupported: {} ({} problems, see log)", data.problems.front(),
                           data.problems.size()),
               NotificationIcon::Error);
        return;
    }

    auto const physics =
        tp::Physics::forTps(static_cast<double>(settingInt("tps")),
                            static_cast<double>(settingInt("cps-limit")));
    double const interval = CCDirector::get()->getAnimationInterval();
    log::info("frame rate cap {:.0f} fps, sim {} tps, min press gap {} ticks",
              interval > 0.0 ? 1.0 / interval : 0.0, physics.ticksPerSecond,
              physics.minPressGap);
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

    auto job = std::make_shared<SearchJob>(
        tp::World(std::move(data.objects), startX, startY, physics));
    std::thread([job, live] {
        tp::SearchOptions options;
        options.cancel = &job->cancel;
        options.reportEveryMs = live ? 16 : 50;
        options.onProgress = [&](int furthest, std::size_t states,
                                 std::vector<tp::State> const& branch) {
            job->furthestTick = furthest;
            job->states = states;
            if (live) {
                std::lock_guard lock(job->mutex);
                job->branch = branch;
            }
        };
        try {
            job->result = tp::solve(job->world, options);
        } catch (std::exception const& e) {
            log::error("search failed: {}", e.what());
            job->result = {};
        }
        job->states = job->result.states;
        job->done = true;
    }).detach();

    auto* overlay = SearchOverlay::create(job, live);
    m_fields->overlay = overlay;
    m_fields->job = job;
    this->addChild(overlay, 10000);
}

// Lists saved macros, exports them and starts searches.
class PathfinderPopup : public geode::Popup {
public:
    static PathfinderPopup* create() {
        auto* ret = new PathfinderPopup();
        if (ret->setupPopup()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

private:
    static constexpr float kWidth = 440.f;
    static constexpr float kHeight = 270.f;
    static constexpr float kListWidth = 250.f;
    static constexpr float kListHeight = 190.f;
    static constexpr float kRowHeight = 30.f;

    geode::ScrollLayer* m_list = nullptr;
    std::vector<std::filesystem::path> m_files;

    bool setupPopup() {
        if (!Popup::init(kWidth, kHeight)) return false;
        this->setTitle("Pathfinder");

        auto* listBg = CCLayerColor::create({0, 0, 0, 80}, kListWidth, kListHeight);
        listBg->setPosition({15.f, 30.f});
        m_mainLayer->addChild(listBg);
        auto* listTitle = CCLabelBMFont::create("Macros", "bigFont.fnt");
        listTitle->setScale(0.4f);
        listTitle->setPosition({15.f + kListWidth / 2, 30.f + kListHeight + 10.f});
        m_mainLayer->addChild(listTitle);

        m_list = geode::ScrollLayer::create({kListWidth, kListHeight});
        m_list->setPosition({15.f, 30.f});
        m_mainLayer->addChild(m_list);

        float const right = 15.f + kListWidth + (kWidth - 15.f - kListWidth) / 2;

        auto addInput = [&](char const* label, char const* key, float y) {
            auto* text = CCLabelBMFont::create(label, "bigFont.fnt");
            text->setScale(0.35f);
            text->setPosition({right, y + 22.f});
            m_mainLayer->addChild(text);
            auto* input = geode::TextInput::create(90.f, "0");
            input->setCommonFilter(geode::CommonFilter::Uint);
            input->setString(std::to_string(settingInt(key)));
            std::string const id = key;
            input->setCallback([id](std::string const& value) {
                int64_t n = 0;
                for (char c : value) {
                    if (c < '0' || c > '9') break;
                    n = std::min<int64_t>(n * 10 + (c - '0'), 100000);
                }
                if (id == "tps" && n < 30) return;  // wait until a usable rate is typed
                Mod::get()->setSettingValue<int64_t>(id, n);
            });
            input->setPosition({right, y});
            m_mainLayer->addChild(input);
        };
        addInput("TPS", "tps", 200.f);
        addInput("CPS limit (0 = off)", "cps-limit", 150.f);

        auto addButton = [&](char const* text, SEL_MenuHandler handler, float y, float scale) {
            auto* sprite = ButtonSprite::create(text);
            sprite->setScale(scale);
            auto* button = CCMenuItemSpriteExtra::create(sprite, this, handler);
            m_buttonMenu->addChildAtPosition(button, geode::Anchor::BottomLeft, {right, y});
        };
        addButton("Pathfind", menu_selector(PathfinderPopup::onPathfind), 105.f, 0.7f);
        addButton("Pathfind (live)", menu_selector(PathfinderPopup::onLive), 72.f, 0.6f);
        addButton("Settings", menu_selector(PathfinderPopup::onSettings), 40.f, 0.5f);

        this->refreshList();
        return true;
    }

    void refreshList() {
        m_files.clear();
        std::error_code ec;
        for (auto const& entry : std::filesystem::directory_iterator(macroDir(), ec)) {
            if (entry.is_regular_file(ec) && entry.path().extension() == ".txt") {
                m_files.push_back(entry.path());
            }
        }
        std::sort(m_files.begin(), m_files.end());

        auto* content = m_list->m_contentLayer;
        content->removeAllChildren();
        float const height = std::max(kListHeight, kRowHeight * m_files.size());
        content->setContentSize({kListWidth, height});

        if (m_files.empty()) {
            auto* empty = CCLabelBMFont::create("No macros yet", "bigFont.fnt");
            empty->setScale(0.35f);
            empty->setOpacity(150);
            empty->setPosition({kListWidth / 2, height / 2});
            content->addChild(empty);
        }

        for (std::size_t i = 0; i < m_files.size(); ++i) {
            float const y = height - (i + 0.5f) * kRowHeight;
            std::string name;
            try {
                name = m_files[i].stem().string();
            } catch (...) {
                name = "macro";
            }
            auto* label = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
            label->setAnchorPoint({0.f, 0.5f});
            label->limitLabelWidth(140.f, 0.4f, 0.1f);
            label->setPosition({8.f, y});
            content->addChild(label);

            auto* menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            auto addRowButton = [&](char const* text, SEL_MenuHandler handler, float x) {
                auto* sprite = ButtonSprite::create(text);
                sprite->setScale(0.4f);
                auto* button = CCMenuItemSpriteExtra::create(sprite, this, handler);
                button->setTag(static_cast<int>(i));
                button->setPosition({x, y});
                menu->addChild(button);
            };
            addRowButton("Export", menu_selector(PathfinderPopup::onExport), 180.f);
            addRowButton("X", menu_selector(PathfinderPopup::onDelete), 232.f);
            content->addChild(menu);
        }
        m_list->scrollToTop();
        geode::cocos::handleTouchPriority(this, true);
    }

    std::filesystem::path const* fileFor(CCObject* sender) const {
        auto const index = static_cast<std::size_t>(static_cast<CCNode*>(sender)->getTag());
        return index < m_files.size() ? &m_files[index] : nullptr;
    }

    void onExport(CCObject* sender) {
        auto const* file = this->fileFor(sender);
        if (!file) return;
        auto const dir = exportDir();
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        auto const target = dir / file->filename();
        std::filesystem::copy_file(*file, target,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            notify("Export failed, see log.", NotificationIcon::Error);
            log::error("export failed: {}", ec.message());
            return;
        }
        notify(fmt::format("Exported {}", describePath(target.filename())),
               NotificationIcon::Success);
        geode::utils::file::openFolder(dir);
    }

    void onDelete(CCObject* sender) {
        auto const* file = this->fileFor(sender);
        if (!file) return;
        std::error_code ec;
        std::filesystem::remove(*file, ec);
        this->refreshList();
    }

    void start(bool live) {
        auto* play = PlayLayer::get();
        if (!play) return;
        this->onClose(nullptr);
        if (auto* pause = CCDirector::get()->getRunningScene()->getChildByType<PauseLayer>(0)) {
            pause->onResume(nullptr);
        }
        static_cast<TickpathPlayLayer*>(play)->startSearch(live);
    }

    void onPathfind(CCObject*) { this->start(false); }
    void onLive(CCObject*) { this->start(true); }
    void onSettings(CCObject*) { geode::openSettingsPopup(Mod::get()); }
};

class $modify(TickpathGameLayer, GJBaseGameLayer) {
    // The game stays frozen while a search runs, so the level doesn't play behind it.
    void update(float dt) {
        auto* play = PlayLayer::get();
        if (play && static_cast<GJBaseGameLayer*>(play) == this &&
            static_cast<TickpathPlayLayer*>(play)->isSearching()) {
            return;
        }
        GJBaseGameLayer::update(dt);
    }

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

        auto* sprite = ButtonSprite::create("Pathfinder");
        sprite->setScale(0.5f);
        auto* button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(TickpathPauseLayer::onPathfinder));

        auto* stopSprite = ButtonSprite::create("Stop bot");
        stopSprite->setScale(0.4f);
        auto* stop = CCMenuItemSpriteExtra::create(
            stopSprite, this, menu_selector(TickpathPauseLayer::onStopBot));
        stop->setPositionY(26.f);

        auto* menu = CCMenu::create();
        menu->addChild(button);
        menu->addChild(stop);
        auto const size = CCDirector::get()->getWinSize();
        menu->setPosition({size.width - 60.f, 22.f});
        menu->setID("pathfinder-menu"_spr);
        this->addChild(menu);
    }

    void onPathfinder(CCObject*) {
        if (auto* popup = PathfinderPopup::create()) popup->show();
    }

    void onStopBot(CCObject*) {
        if (auto* play = PlayLayer::get()) static_cast<TickpathPlayLayer*>(play)->stopBot();
    }
};
