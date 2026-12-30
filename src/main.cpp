#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/binding/UILayer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <deque>

using namespace geode::prelude;
using SteadyClock = std::chrono::steady_clock;

class InputOverlay : public CCNode {
    // [player][button - 1], where 1 = jump, 2 = left, 3 = right
    std::array<std::array<CCScale9Sprite*, 3>, 2> m_keys{};
    CCLabelBMFont* m_stats = nullptr;
    std::deque<SteadyClock::time_point> m_recent;
    ccColor3B m_pressColor{};
    GLubyte m_opacity = 190;
    bool m_twoPlayer = false;
    int m_total = 0;
    int m_shownTotal = 0;
    int m_shownCps = 0;

    void paint(CCScale9Sprite* key, bool down) {
        key->setColor(down ? m_pressColor : ccColor3B{0, 0, 0});
        key->setOpacity(down ? m_opacity : static_cast<GLubyte>(m_opacity / 2));
    }

    void addKey(int player, int button, char const* text, float x, float y, float width) {
        auto bg = CCScale9Sprite::create("square02b_001.png");
        bg->setContentSize({width * 2.f, 60.f});
        bg->setScale(.5f);
        bg->setPosition({x + width / 2.f, y + 15.f});
        this->addChild(bg);

        auto label = CCLabelBMFont::create(text, "bigFont.fnt");
        label->limitLabelWidth(width - 8.f, .5f, .1f);
        label->setPosition(bg->getPosition());
        label->setOpacity(m_opacity);
        this->addChild(label, 1);

        m_keys[player][button - 1] = bg;
        this->paint(bg, false);
    }

    bool setup(bool platformer, bool twoPlayer) {
        if (!CCNode::init()) return false;

        auto mod = Mod::get();
        m_twoPlayer = twoPlayer;
        m_pressColor = mod->getSettingValue<ccColor3B>("press-color");
        m_opacity = static_cast<GLubyte>(mod->getSettingValue<int64_t>("opacity"));
        bool showStats = mod->getSettingValue<bool>("show-stats");

        float base = showStats ? 16.f : 0.f;
        int rows = twoPlayer ? 2 : 1;
        for (int p = 0; p < rows; ++p) {
            float x = 0.f;
            float y = base + p * 33.f;
            if (platformer) {
                this->addKey(p, 2, "<", x, y, 30.f);
                x += 33.f;
                this->addKey(p, 3, ">", x, y, 30.f);
                x += 33.f;
            }
            char const* jump = twoPlayer ? (p == 0 ? "P1" : "P2") : "JUMP";
            this->addKey(p, 1, jump, x, y, 46.f);
        }

        if (showStats) {
            m_stats = CCLabelBMFont::create("0 CPS | 0", "bigFont.fnt");
            m_stats->setAnchorPoint({0.f, .5f});
            m_stats->setPosition({1.f, 7.f});
            m_stats->setScale(.35f);
            m_stats->setOpacity(m_opacity);
            this->addChild(m_stats);
        }

        float width = std::max(platformer ? 112.f : 46.f, showStats ? 90.f : 0.f);
        float height = base + rows * 33.f - 3.f;
        float scale = static_cast<float>(mod->getSettingValue<double>("scale"));
        float px = static_cast<float>(mod->getSettingValue<double>("pos-x")) / 100.f;
        float py = static_cast<float>(mod->getSettingValue<double>("pos-y")) / 100.f;
        auto win = CCDirector::get()->getWinSize();

        this->setContentSize({width, height});
        this->setScale(scale);
        this->setPosition({(win.width - width * scale) * px, (win.height - height * scale) * py});
        this->scheduleUpdate();
        return true;
    }

    void update(float) override {
        auto now = SteadyClock::now();
        while (!m_recent.empty() && now - m_recent.front() >= std::chrono::seconds(1)) {
            m_recent.pop_front();
        }
        int cps = static_cast<int>(m_recent.size());
        if (!m_stats || (cps == m_shownCps && m_total == m_shownTotal)) return;

        m_shownCps = cps;
        m_shownTotal = m_total;
        m_stats->setString(fmt::format("{} CPS | {}", cps, m_total).c_str());
    }

public:
    static InputOverlay* create(bool platformer, bool twoPlayer) {
        auto ret = new InputOverlay();
        if (ret->setup(platformer, twoPlayer)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    void input(bool down, int button, bool isPlayer1) {
        if (button < 1 || button > 3) return;
        int player = (m_twoPlayer && !isPlayer1) ? 1 : 0;
        auto key = m_keys[player][button - 1];
        if (!key) return;

        this->paint(key, down);
        if (down) {
            m_recent.push_back(SteadyClock::now());
            ++m_total;
        }
    }

    void releaseAll() {
        for (auto& row : m_keys) {
            for (auto key : row) {
                if (key) this->paint(key, false);
            }
        }
    }

    void resetCount() {
        m_total = 0;
        m_recent.clear();
    }
};

static InputOverlay* findOverlay(GJBaseGameLayer* layer) {
    if (!layer->m_uiLayer) return nullptr;
    return static_cast<InputOverlay*>(layer->m_uiLayer->getChildByID("overlay"_spr));
}

class $modify(GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
        if (auto overlay = findOverlay(this)) overlay->input(down, button, isPlayer1);
    }
};

class $modify(PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        if (!Mod::get()->getSettingValue<bool>("enabled")) return;
        if (!m_uiLayer || !m_levelSettings || findOverlay(this)) return;

        auto overlay = InputOverlay::create(
            m_levelSettings->m_platformerMode, m_levelSettings->m_twoPlayerMode
        );
        if (!overlay) return;
        overlay->setID("overlay"_spr);
        m_uiLayer->addChild(overlay, 100);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!Mod::get()->getSettingValue<bool>("reset-on-attempt")) return;
        if (auto overlay = findOverlay(this)) overlay->resetCount();
    }

    void pauseGame(bool unfocused) {
        if (auto overlay = findOverlay(this)) overlay->releaseAll();
        PlayLayer::pauseGame(unfocused);
    }
};
