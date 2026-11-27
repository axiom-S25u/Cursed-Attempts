#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <random>

using namespace geode::prelude;

namespace {
struct Curse {
    char const* key;
    char const* name;
    char const* description;
    char const* icon;
};
constexpr std::array<Curse, 7> curses{{
    {"mini", "Mini Mode", "ur mini now", "[.]"},
    {"release", "Release to Jump", "let go to jump buddy", "^"},
    {"tunnel", "Dark Edges", "peripheral vision\nsold separately", "(o)"},
    {"opacity", "Transparent Icon", "random opacity\n1% to 65%", "1-65%"},
    {"mirror", "Mirrored View", "something looks\nbackwards", "<->"},
    {"rock", "Rocking Screen", "bro the screen\nwont sit still", "~"},
    {"blackout", "Blackouts", "forgot to pay the\nelectricity bill", "X"}
}};
std::mt19937 randomEngine{std::random_device{}()};
PlayLayer* challenge = nullptr;
bool selecting = false;
int activeCurse = -1;
float curseTime = 0.f;

std::vector<int> enabledCurses() {
    std::vector<int> result;
    for (int i = 0; i < static_cast<int>(curses.size()); ++i) {
        if (Mod::get()->getSettingValue<bool>(curses[i].key)) result.push_back(i);
    }
    return result;
}

CCLabelBMFont* label(char const* text, CCNode* parent, CCPoint pos, float scale) {
    auto result = CCLabelBMFont::create(text, "bigFont.fnt");
    result->setScale(scale);
    result->setPosition(pos);
    parent->addChild(result);
    return result;
}

class CardOverlay : public CCLayerColor {
    enum class Phase { Enter, Spread, Pick, Flip, Reveal, Stack, Exit, Fade, Finished };
    Phase m_phase = Phase::Enter;
    float m_time = 0.f;
    bool m_guess = false;
    int m_focus = 1;
    int m_selected = -1;
    CCSize m_size;
    CCMenu* m_menu = nullptr;
    CCLabelBMFont* m_heading = nullptr;
    std::array<int, 3> m_choices{};
    std::array<CCMenuItemSpriteExtra*, 3> m_cards{};
    std::array<CCNode*, 3> m_fronts{};
    std::array<CCNode*, 3> m_backs{};
    std::array<CCPoint, 3> m_spots{};
    std::function<void(int)> m_done;
    std::function<void()> m_quit;

    void phase(Phase next) {
        m_phase = next;
        m_time = 0.f;
    }
    void focus() {
        for (int i = 0; i < 3; ++i) {
            static_cast<CCSprite*>(m_cards[i]->getNormalImage()->getChildByTag(100))->setColor(i == m_focus ? ccc3(255, 235, 190) : ccc3(215, 195, 245));
        }
    }
    void choose(int index) {
        if (m_phase != Phase::Pick) return;
        m_selected = index;
        m_focus = index;
        focus();
        m_heading->setString("good luck buddy");
        if (m_guess) {
            phase(Phase::Flip);
        } else {
            phase(Phase::Reveal);
        }
    }
public:
    static CardOverlay* create(std::vector<int> const& pool, bool guessMode, std::function<void(int)> done, std::function<void()> quit) {
        auto ret = new CardOverlay;
        if (!ret->initWithColor(ccc4(0, 0, 0, 185))) {
            delete ret;
            return nullptr;
        }
        ret->autorelease();
        ret->m_done = std::move(done);
        ret->m_quit = std::move(quit);
        ret->setup(pool, guessMode);
        return ret;
    }
    void setup(std::vector<int> pool, bool guessMode) {
        m_size = CCDirector::sharedDirector()->getWinSize();
        m_guess = guessMode;
        if (pool.empty()) {
            unscheduleUpdate();
            label("enable at least one curse in settings", this, m_size / 2, 0.55f);
            setKeyboardEnabled(true);
            auto menu = CCMenu::create();
            menu->setPosition(ccp(m_size.width / 2, 45));
            auto exit = CCMenuItemSpriteExtra::create(ButtonSprite::create("Exit"), this, menu_selector(CardOverlay::onQuit));
            menu->addChild(exit);
            addChild(menu);
            return;
        }
        std::shuffle(pool.begin(), pool.end(), randomEngine);
        m_menu = CCMenu::create();
        m_menu->setPosition(CCPointZero);
        addChild(m_menu);
        m_heading = label(m_guess ? "pick one. no peeking" : "pick your curse", this, ccp(m_size.width / 2, m_size.height - 32), 0.8f);
        float width = std::min(135.f, (m_size.width - 48.f) / 3.f);
        float height = std::min(175.f, m_size.height - 100.f);
        for (int i = 0; i < 3; ++i) {
            m_choices[i] = pool[i % pool.size()];
            auto const& curse = curses[m_choices[i]];
            auto face = CCScale9Sprite::create("square02_001.png");
            face->setOpacity(0);
            face->setContentSize(CCSizeMake(width, height));
            auto art = CCSprite::create((Mod::get()->getResourcesDir() / "card-front.png").string().c_str());
            art->setScaleX(width / art->getContentSize().width);
            art->setScaleY(height / art->getContentSize().height);
            art->setPosition(ccp(width / 2, height / 2));
            art->setTag(100);
            face->addChild(art);
            auto front = CCNode::create();
            face->addChild(front);
            auto name = label(curse.name, front, ccp(width / 2, height - 28), 0.45f);
            name->limitLabelWidth(width - 22, 0.45f, 0.2f);
            label(curse.icon, front, ccp(width / 2, height / 2 + 8), 0.9f);
            auto desc = label(curse.description, front, ccp(width / 2, 33), 0.45f);
            desc->setAlignment(kCCTextAlignmentCenter);
            desc->limitLabelWidth(width - 24, 0.35f, 0.18f);
            auto back = CCNode::create();
            face->addChild(back);
            auto backArt = CCSprite::create((Mod::get()->getResourcesDir() / "card-back.png").string().c_str());
            backArt->setScaleX(width / backArt->getContentSize().width);
            backArt->setScaleY(height / backArt->getContentSize().height);
            backArt->setPosition(ccp(width / 2, height / 2));
            back->addChild(backArt);
            label("CURSED", back, ccp(width / 2, 25), 0.55f);
            front->setVisible(!m_guess);
            back->setVisible(m_guess);
            m_fronts[i] = front;
            m_backs[i] = back;
            auto card = CCMenuItemSpriteExtra::create(face, this, menu_selector(CardOverlay::onCard));
            card->setTag(i);
            card->m_scaleMultiplier = 1.f;
            card->setPosition(ccp(m_size.width + width, m_size.height / 2));
            m_menu->addChild(card);
            m_cards[i] = card;
            m_spots[i] = ccp(m_size.width / 2 + (i - 1) * (width + 10), m_size.height / 2);
        }
        setKeyboardEnabled(true);
        scheduleUpdate();
        focus();
    }
    void onCard(CCObject* sender) { choose(sender->getTag()); }
    void onQuit(CCObject*) { m_quit(); }
    void keyBackClicked() override { m_quit(); }
    void keyDown(enumKeyCodes key, double timestamp) override {
        if (key == KEY_Escape) { m_quit(); return; }
        if (m_phase != Phase::Pick) return;
        if (key == KEY_Left) m_focus = (m_focus + 2) % 3;
        if (key == KEY_Right) m_focus = (m_focus + 1) % 3;
        if (key == KEY_Enter || key == KEY_Space) choose(m_focus);
        focus();
    }
    void update(float dt) override {
        m_time += dt;
        auto center = ccp(m_size.width / 2, m_size.height / 2);
        auto outside = ccp(m_size.width + 180, center.y);
        float duration = 0.6f;
        if (m_phase == Phase::Spread) duration = 0.55f;
        if (m_phase == Phase::Fade) duration = 0.45f;
        float t = std::clamp(m_time / duration, 0.f, 1.f);
        float eased = t * t * (3.f - 2.f * t);
        for (int i = 0; i < 3; ++i) {
            if (m_phase == Phase::Enter) m_cards[i]->setPosition(outside + (center - outside) * eased);
            if (m_phase == Phase::Spread) m_cards[i]->setPosition(center + (m_spots[i] - center) * eased);
            if (m_phase == Phase::Stack) m_cards[i]->setPosition(m_spots[i] + (m_spots[m_selected] - m_spots[i]) * eased);
            if (m_phase == Phase::Exit) m_cards[i]->setPosition(m_spots[m_selected] + (outside - m_spots[m_selected]) * eased);
            if (m_phase == Phase::Flip) {
                float flip = std::clamp(m_time / 0.55f, 0.f, 1.f);
                m_cards[i]->setScaleX(std::abs(1.f - 2.f * flip));
                m_fronts[i]->setVisible(flip >= 0.5f);
                m_backs[i]->setVisible(flip < 0.5f);
            }
        }
        switch (m_phase) {
            case Phase::Enter: if (t >= 1) phase(Phase::Spread); break;
            case Phase::Spread: if (t >= 1) phase(Phase::Pick); break;
            case Phase::Flip: if (m_time >= 0.55f) phase(Phase::Reveal); break;
            case Phase::Reveal:
                if (m_time >= (m_guess ? 1.2f : 0.65f)) {
                    m_menu->reorderChild(m_cards[m_selected], 5);
                    phase(Phase::Stack);
                }
                break;
            case Phase::Stack: if (t >= 1) phase(Phase::Exit); break;
            case Phase::Exit:
                if (t >= 1) phase(Phase::Fade);
                break;
            case Phase::Fade:
                setOpacity(static_cast<GLubyte>(185 * (1.f - t)));
                m_heading->setOpacity(static_cast<GLubyte>(255 * (1.f - t)));
                if (t >= 1) {
                    phase(Phase::Finished);
                    unscheduleUpdate();
                    m_done(m_choices[m_selected]);
                }
                break;
            default: break;
        }
    }
};
}

class $modify(CursedPlayLayer, PlayLayer) {
    struct Fields {
        PlayLayer* owner = nullptr;
        bool active = false;
        bool quitting = false;
        bool ready = false;
        bool musicStarted = false;
        bool pressed[2] = {false, false};
        bool blocked[2] = {true, true};
        unsigned attempts = 0;
        GLubyte iconOpacity = 255;
        CardOverlay* cards = nullptr;
        CCNode* effects = nullptr;
        CCLabelBMFont* name = nullptr;
        CCLayerColor* blackout = nullptr;

        ~Fields() {
            if (owner && challenge == owner) {
                challenge = nullptr;
                selecting = false;
            }
        }
    };
    bool init(GJGameLevel* level, bool skip) {
        m_fields->active = Mod::get()->getSettingValue<bool>("enabled") && !level->isPlatformer() && !skip;
        if (m_fields->active) {
            auto copy = level->duplicate();
            if (!copy) return false;
            copy->setLevelID(0);
            copy->setAttempts(0);
            copy->setJumps(0);
            copy->setClicks(0);
            copy->setAttemptTime(0);
            level = copy;
        }
        if (m_fields->active) {
            m_fields->owner = this;
            challenge = this;
            selecting = true;
            activeCurse = -1;
        }
        if (!PlayLayer::init(level, skip)) {
            if (challenge == this) { challenge = nullptr; selecting = false; }
            return false;
        }
        if (m_fields->active) {
            m_isTestMode = true;
            m_fields->ready = true;
            m_isPaused = true;
            auto size = CCDirector::sharedDirector()->getWinSize();
            auto hud = CCNode::create();
            hud->setID("cursed-hud");
            addChild(hud, 10000);
            m_fields->name = label("", hud, ccp(size.width / 2, size.height - 26), 0.45f);
            beginSelection();
        }
        return true;
    }
    void onEnterTransitionDidFinish() {
        PlayLayer::onEnterTransitionDidFinish();
        if (m_fields->active && selecting) {
            m_isPaused = true;
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_MACOS)
            PlatformToolbox::showCursor();
            PlatformToolbox::toggleLockCursor(false);
#endif
        }
    }
    void clearCurse() {
        activeCurse = -1;
        curseTime = 0;
        if (m_fields->effects) {
            m_fields->effects->removeFromParentAndCleanup(true);
            m_fields->effects = nullptr;
            m_fields->blackout = nullptr;
        }
        for (auto player : {m_player1, m_player2}) if (player) player->setOpacity(255);
    }
    void beginSelection(bool countAttempt = true) {
        clearCurse();
        selecting = true;
        m_fields->musicStarted = false;
        m_isTestMode = true;
        m_isPaused = true;
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_MACOS)
        PlatformToolbox::showCursor();
        PlatformToolbox::toggleLockCursor(false);
#endif
        if (countAttempt) ++m_fields->attempts;
        FMODAudioEngine::sharedEngine()->pauseAllMusic(true);
        if (m_fields->cards) m_fields->cards->removeFromParentAndCleanup(true);
        m_fields->cards = nullptr;
        auto pool = enabledCurses();
        bool guessMode = Mod::get()->getSettingValue<bool>("guess-mode");
        log::info("Attempt {} settings: guess-mode={}, enabled curses={}", m_fields->attempts, guessMode, pool.size());
        m_fields->cards = CardOverlay::create(pool, guessMode, [this](int curse) { finishSelection(curse); }, [this] { onQuit(); });
        addChild(m_fields->cards, 20000);
        m_fields->name->setString("choose your curse");
        for (int i = 0; i < 2; ++i) {
            m_fields->pressed[i] = false;
            m_fields->blocked[i] = true;
            GJBaseGameLayer::handleButton(false, 1, i == 0);
        }
    }
    void finishSelection(int curse) {
        activeCurse = curse;
        selecting = false;
        m_isPaused = true;
        PlayLayer::resume();
        m_isPaused = false;
        scheduleUpdate();
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_MACOS)
        PlatformToolbox::hideCursor();
#endif
        if (m_fields->cards) {
            m_fields->cards->setVisible(false);
            m_fields->cards->setKeyboardEnabled(false);
        }
        m_fields->name->setString(curse < 0 ? "curses disabled" : fmt::format("{}  |  cursed attempt {}", curses[curse].name, m_fields->attempts).c_str());
        auto size = CCDirector::sharedDirector()->getWinSize();
        auto effects = CCNode::create();
        addChild(effects, 9000);
        if (m_uiLayer) reorderChild(m_uiLayer, 10001);
        for (auto node : {static_cast<CCNode*>(m_percentageLabel), static_cast<CCNode*>(m_progressBar), static_cast<CCNode*>(m_progressFill)}) {
            if (node && node->getParent() == this) reorderChild(node, 10001);
        }
        m_fields->effects = effects;
        if (curse == 3) {
            int percent = std::uniform_int_distribution<int>(1, 65)(randomEngine);
            m_fields->iconOpacity = static_cast<GLubyte>(std::lround(255.f * percent / 100.f));
            for (auto player : {m_player1, m_player2}) {
                if (player) player->setOpacity(m_fields->iconOpacity);
            }
        }
        if (curse == 0) {
            for (auto player : {m_player1, m_player2}) if (player) player->togglePlayerScale(true, true);
        }
        if (curse == 2) {
            for (int layer = 0; layer < 4; ++layer) {
                int side = layer % 2;
                auto shade = CCLayerGradient::create(
                    ccc4(0, 0, 0, side == 0 ? 255 : 0),
                    ccc4(0, 0, 0, side == 0 ? 0 : 255), ccp(1, 0));
                shade->setContentSize(CCSizeMake(size.width * 0.4f, size.height));
                shade->setPositionX(side == 0 ? 0 : size.width * 0.6f);
                effects->addChild(shade);
            }
        }
        if (curse == 6) {
            m_fields->blackout = CCLayerColor::create(ccc4(0, 0, 0, 0), size.width, size.height);
            effects->addChild(m_fields->blackout);
        }
        PlayLayer::startGame();
        if (curse == 1) {
            GJBaseGameLayer::handleButton(true, 1, true);
            GJBaseGameLayer::handleButton(false, 1, true);
        }
        if (!m_fields->musicStarted) {
            m_fields->musicStarted = true;
            PlayLayer::startMusic();
        }
#ifdef GEODE_IS_IOS
        auto audio = FMODAudioEngine::sharedEngine();
        for (auto const& entry : audio->m_fmodMusic) audio->resumeMusic(entry.first);
#else
        FMODAudioEngine::sharedEngine()->resumeAllMusic();
#endif
    }
    void resetLevel() {
        if (!m_fields->active) { PlayLayer::resetLevel(); return; }
        selecting = true;
        clearCurse();
        m_isPaused = false;
        PlayLayer::resetLevel();
        m_isTestMode = true;
        if (m_fields->ready) beginSelection();
    }
    void startMusic() {
        if (m_fields->active && selecting) return;
        m_fields->musicStarted = true;
        PlayLayer::startMusic();
    }
    void togglePracticeMode(bool enabled) {
        if (!m_fields->active) PlayLayer::togglePracticeMode(enabled);
    }
    void pauseGame(bool unfocused) {
        if (m_fields->active && selecting) return;
        PlayLayer::pauseGame(unfocused);
    }
    void resume() {
        PlayLayer::resume();
        if (!m_fields->active || selecting || activeCurse != 1) return;
        GJBaseGameLayer::handleButton(true, 1, true);
        GJBaseGameLayer::handleButton(false, 1, true);
    }
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (!m_fields->active || selecting) return;
        m_isTestMode = true;
        curseTime += dt;
        if (activeCurse == 3) {
            for (auto player : {m_player1, m_player2}) if (player) player->setOpacity(m_fields->iconOpacity);
        }
        if (m_fields->blackout) {
            float t = std::fmod(curseTime, 4.f);
            float darkness = t < 3.25f ? 0.f : t < 3.45f ? (t - 3.25f) / 0.2f : t < 3.8f ? 1.f : (4.f - t) / 0.2f;
            m_fields->blackout->setOpacity(static_cast<GLubyte>(255 * std::clamp(darkness, 0.f, 1.f)));
        }
    }
    void levelComplete() {
        if (!m_fields->active) { PlayLayer::levelComplete(); return; }
        if (selecting) return;
        selecting = true;
        FMODAudioEngine::sharedEngine()->pauseAllMusic(true);
        FLAlertLayer::create("curse defeated", fmt::format("{}\n{}\n{} cursed attempts", m_level->m_levelName, activeCurse < 0 ? "curses disabled" : curses[activeCurse].name, m_fields->attempts), "GG")->show();
        onQuit();
    }
    void onQuit() {
        m_fields->quitting = true;
        PlayLayer::onQuit();
    }
    void onExit() {
        bool endingChallenge = m_fields->quitting && challenge == this;
        if (endingChallenge) {
            if (m_fields->cards) m_fields->cards->removeFromParentAndCleanup(true);
            m_fields->cards = nullptr;
            clearCurse();
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_MACOS)
            PlatformToolbox::showCursor();
            PlatformToolbox::toggleLockCursor(false);
#endif
        }
        PlayLayer::onExit();
        if (endingChallenge && challenge == this) {
            challenge = nullptr;
            selecting = false;
        }
    }
};

class $modify(CursedGameplay, GJBaseGameLayer) {
    void update(float dt) {
        if (static_cast<GJBaseGameLayer*>(this) == challenge && selecting) return;
        GJBaseGameLayer::update(dt);
    }
    void handleButton(bool down, int button, bool player1) {
        if (static_cast<GJBaseGameLayer*>(this) != challenge) { GJBaseGameLayer::handleButton(down, button, player1); return; }
        auto layer = static_cast<CursedPlayLayer*>(challenge);
        int index = player1 ? 0 : 1;
        if (selecting) {
            layer->m_fields->pressed[index] = false;
            return;
        }
        if (button != 1) { GJBaseGameLayer::handleButton(down, button, player1); return; }
        if (layer->m_fields->blocked[index]) {
            if (!down) return;
            layer->m_fields->blocked[index] = false;
        }
        if (activeCurse == 1) {
            if (down == layer->m_fields->pressed[index]) return;
            layer->m_fields->pressed[index] = down;
            GJBaseGameLayer::handleButton(!down, button, player1);
        } else {
            GJBaseGameLayer::handleButton(down, button, player1);
        }
    }
    void visit() {
        if (static_cast<GJBaseGameLayer*>(this) != challenge || selecting || (activeCurse != 4 && activeCurse != 5)) {
            GJBaseGameLayer::visit();
            return;
        }
        std::vector<CCNode*> hud;
        for (auto child : getChildrenExt()) {
            if (child->isVisible() && (child == m_uiLayer || child->getID() == "cursed-hud" || child->getZOrder() >= 100)) {
                hud.push_back(child);
                child->setVisible(false);
            }
        }
        auto size = CCDirector::sharedDirector()->getWinSize();
        kmGLPushMatrix();
        kmGLTranslatef(size.width / 2, size.height / 2, 0);
        if (activeCurse == 4) kmGLScalef(-1, 1, 1);
        if (activeCurse == 5) {
#ifndef GEODE_IS_IOS
            kmGLRotatef(4.f * std::sin(curseTime * 1.570796327f), 0, 0, 1);
#endif
            kmGLScalef(1.15f, 1.15f, 1);
        }
        kmGLTranslatef(-size.width / 2, -size.height / 2, 0);
        GJBaseGameLayer::visit();
        kmGLPopMatrix();
        for (auto child : hud) { child->setVisible(true); child->visit(); }
    }
};

bool inChallenge() { return challenge != nullptr; }
class $modify(CursedStats, GameStatsManager) {
    void incrementStat(char const* key, int amount) {
        if (!inChallenge()) GameStatsManager::incrementStat(key, amount);
    }
    void completedLevel(GJGameLevel* level) {
        if (!inChallenge()) GameStatsManager::completedLevel(level);
    }
#ifndef GEODE_IS_IOS
    void completedDemonLevel(GJGameLevel* level) {
        if (!inChallenge()) GameStatsManager::completedDemonLevel(level);
    }
    void storeSecretCoin(char const* key) {
        if (!inChallenge()) GameStatsManager::storeSecretCoin(key);
    }
#endif
#ifndef GEODE_IS_ARM_MAC
    void storeUserCoin(char const* key) {
        if (!inChallenge()) GameStatsManager::storeUserCoin(key);
    }
#endif
};
class $modify(CursedRecords, GJGameLevel) {
    void savePercentage(int percent, bool practice, int clicks, int attempts, bool valid) {
        if (!inChallenge()) GJGameLevel::savePercentage(percent, practice, clicks, attempts, valid) ;
    }
};
