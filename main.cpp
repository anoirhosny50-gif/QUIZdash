// Quiz Dash : des questions du cours FlashTube pendant les niveaux de Geometry Dash.
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/PauseLayer.hpp>
#include <Geode/ui/TextArea.hpp>
#include <algorithm>
#include <functional>
#include <random>
#include <string>
#include <vector>
#include "questions.hpp"

using namespace geode::prelude;

/* ---------- tirage des questions : jamais deux fois la meme avant d'avoir fait le tour ---------- */
static std::mt19937& qdRng() { static std::mt19937 r{std::random_device{}()}; return r; }
static std::vector<int> g_bag;
static int g_bagDeck = -1;

static int qdNext() {
    int deck = (int)Mod::get()->getSettingValue<int64_t>("deck");
    if (deck != g_bagDeck || g_bag.empty()) {
        g_bag.clear();
        for (int i = 0; i < QD_COUNT; i++) {
            if (deck <= 0 || QD_QUESTIONS[i].deck == deck - 1) g_bag.push_back(i);
        }
        if (g_bag.empty()) for (int i = 0; i < QD_COUNT; i++) g_bag.push_back(i);
        std::shuffle(g_bag.begin(), g_bag.end(), qdRng());
        g_bagDeck = deck;
    }
    int q = g_bag.back();
    g_bag.pop_back();
    return q;
}

/* ---------- fenetre de question (4 reponses) ---------- */
class QuizLayer : public FLAlertLayer {
protected:
    int m_qi = 0;
    int m_correct = 0;
    bool m_done = false;
    std::function<void(bool)> m_callback;

    void registerWithTouchDispatcher() override {
        CCTouchDispatcher::get()->addTargetedDelegate(this, -500, true);
    }
    void keyBackClicked() override {}

    bool init(int qi, std::function<void(bool)> cb) {
        if (!this->initWithColor({0, 0, 0, 170})) return false;
        m_qi = qi;
        m_callback = std::move(cb);
        m_noElasticity = true;

        auto const& Q = QD_QUESTIONS[qi];
        auto win = CCDirector::get()->getWinSize();
        float W = 470.f, H = 300.f;

        m_mainLayer = CCLayer::create();
        this->addChild(m_mainLayer);

        auto bg = CCScale9Sprite::create("GJ_square01.png", {0.f, 0.f, 80.f, 80.f});
        bg->setContentSize({W, H});
        bg->setPosition(win / 2);
        m_mainLayer->addChild(bg);

        auto title = CCLabelBMFont::create(fmt::format("Porte du savoir - {}", QD_DECKS[Q.deck]).c_str(), "goldFont.fnt");
        title->limitLabelWidth(W - 40.f, .7f, .2f);
        title->setPosition({win.width / 2, win.height / 2 + H / 2 - 20.f});
        m_mainLayer->addChild(title);

        auto qText = SimpleTextArea::create(Q.q, "chatFont.fnt", .62f, W - 40.f);
        qText->setAlignment(kCCTextAlignmentCenter);
        float maxH = 74.f, qh = qText->getContentSize().height;
        if (qh > maxH) qText->setScale(maxH / qh);
        qText->setPosition({win.width / 2, win.height / 2 + H / 2 - 40.f - std::min(qh, maxH) / 2});
        m_mainLayer->addChild(qText);

        std::vector<std::string> opts = {Q.ok, Q.ko[0], Q.ko[1], Q.ko[2]};
        std::vector<int> order = {0, 1, 2, 3};
        std::shuffle(order.begin(), order.end(), qdRng());

        m_buttonMenu = CCMenu::create();
        m_buttonMenu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_buttonMenu);

        float bw = W - 40.f, bh = 38.f, y0 = win.height / 2 + H / 2 - 130.f;
        for (int i = 0; i < 4; i++) {
            int oi = order[i];
            if (oi == 0) m_correct = i;
            auto node = CCNode::create();
            node->setContentSize({bw, bh});
            auto box = CCScale9Sprite::create("GJ_square02.png", {0.f, 0.f, 80.f, 80.f});
            box->setContentSize({bw, bh});
            box->setPosition({bw / 2, bh / 2});
            node->addChild(box);
            auto txt = SimpleTextArea::create(fmt::format("{}. {}", i + 1, opts[oi]), "chatFont.fnt", .5f, bw - 16.f);
            float th = txt->getContentSize().height;
            if (th > bh - 4.f) txt->setScale((bh - 4.f) / th);
            txt->setPosition({bw / 2, bh / 2});
            node->addChild(txt);
            auto btn = CCMenuItemSpriteExtra::create(node, this, menu_selector(QuizLayer::onAnswer));
            btn->setTag(i);
            btn->setPosition({win.width / 2, y0 - i * (bh + 6.f)});
            m_buttonMenu->addChild(btn);
        }

        this->setTouchEnabled(true);
        this->setKeypadEnabled(true);
        geode::cocos::handleTouchPriority(this);
        return true;
    }

    void closeMe() {
        this->setKeypadEnabled(false);
        this->setTouchEnabled(false);
        this->removeFromParentAndCleanup(true);
    }

    void onAnswer(CCObject* sender) {
        if (m_done) return;
        m_done = true;
        bool right = sender->getTag() == m_correct;
        auto cb = m_callback;
        auto const& Q = QD_QUESTIONS[m_qi];
        this->retain();
        this->closeMe();
        if (right) {
            if (cb) cb(true);
        } else {
            std::string msg = fmt::format("<cg>Bonne reponse :</c> {}", Q.ok);
            if (Q.ex && Q.ex[0]) msg += fmt::format("\n\n<cy>Pourquoi :</c> {}", Q.ex);
            createQuickPopup("Mauvaise reponse", msg, "OK", nullptr, 420.f, [cb](FLAlertLayer*, bool) {
                if (cb) cb(false);
            });
        }
        this->release();
    }

public:
    static QuizLayer* create(int qi, std::function<void(bool)> cb) {
        auto ret = new QuizLayer();
        if (ret->init(qi, std::move(cb))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

/* ---------- compte a rebours avant de reprendre (on ne repart jamais d'un coup) ---------- */
class QDCountdown : public CCNode {
    float m_t = 0.f;
    int m_shown = -1;
    CCLabelBMFont* m_label = nullptr;
    std::function<void()> m_done;
public:
    static QDCountdown* create(std::function<void()> done) {
        auto r = new QDCountdown();
        if (r && r->init()) {
            r->autorelease();
            r->m_done = std::move(done);
            auto win = CCDirector::get()->getWinSize();
            r->m_label = CCLabelBMFont::create("3", "bigFont.fnt");
            r->m_label->setPosition(win / 2);
            r->addChild(r->m_label);
            r->setZOrder(1000);
            r->scheduleUpdate();
            return r;
        }
        CC_SAFE_DELETE(r);
        return nullptr;
    }
    void update(float dt) override {
        m_t += dt;
        int n = 3 - (int)(m_t / 0.6f);
        if (n != m_shown && n > 0) {
            m_shown = n;
            m_label->setString(std::to_string(n).c_str());
            m_label->setScale(1.6f);
            m_label->runAction(CCScaleTo::create(0.25f, 1.f));
        }
        if (m_t >= 1.8f) {
            this->unscheduleUpdate();
            auto done = m_done;
            this->removeFromParentAndCleanup(true);
            if (done) done();
        }
    }
};

/* ---------- accroche dans le niveau ---------- */
class $modify(QuizPlayLayer, PlayLayer) {
    struct Fields {
        float next = -1.f;
        bool asking = false;
        bool pending = false;      // une question arrive (avertissement affiche)
        float pendingT = 0.f;
        int resets = 0;            // essais depuis l'entree dans le niveau
        bool askAfterDeath = false;
        CCLabelBMFont* warn = nullptr;
    };

    float interval() {
        return (float)std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("interval"), 5, 50);
    }
    bool afterDeathMode() { return Mod::get()->getSettingValue<int64_t>("mode") == 1; }

    void hideWarn() {
        auto f = m_fields.self();
        if (f->warn) { f->warn->removeFromParentAndCleanup(true); f->warn = nullptr; }
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        auto f = m_fields.self();
        f->asking = false;
        f->pending = false;
        this->hideWarn();
        float pct = this->getCurrentPercent();
        float iv = this->interval();
        /* en entrainement on repart d'un checkpoint : la prochaine porte est apres la position actuelle */
        f->next = (std::floor(pct / iv) + 1.f) * iv;
        /* mode « apres une mort » : une question toutes les N tentatives, posee au debut de l'essai suivant */
        f->resets++;
        int every = (int)std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("deaths"), 1, 20);
        if (this->afterDeathMode() && f->resets > 1 && (f->resets - 1) % every == 0) f->askAfterDeath = true;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto f = m_fields.self();
        if (f->asking) return;
        if (!Mod::get()->getSettingValue<bool>("enabled")) { this->hideWarn(); f->pending = false; return; }
        if (m_isPracticeMode && !Mod::get()->getSettingValue<bool>("practice")) return;
        if (m_levelEndAnimationStarted || m_hasCompletedLevel) return;
        if (!m_player1 || m_player1->m_isDead) return;
        if (this->afterDeathMode()) {
            if (f->askAfterDeath) { f->askAfterDeath = false; this->askQuestion(); }
            return;
        }
        float iv = this->interval();
        if (f->next < 0.f) f->next = iv;
        float pct = this->getCurrentPercent();
        if (!f->pending && pct >= f->next && f->next < 100.f) {
            f->next += iv;
            f->pending = true;
            f->pendingT = 0.f;
            /* avertissement : on ne coupe jamais le joueur sans prevenir */
            auto win = CCDirector::get()->getWinSize();
            f->warn = CCLabelBMFont::create("Question !", "bigFont.fnt");
            f->warn->setPosition({win.width / 2, win.height - 40.f});
            f->warn->setScale(.8f);
            f->warn->setColor({255, 225, 80});
            f->warn->runAction(CCRepeatForever::create(CCSequence::create(CCFadeTo::create(.2f, 120), CCFadeTo::create(.2f, 255), nullptr)));
            this->addChild(f->warn, 1000);
        }
        if (f->pending) {
            f->pendingT += dt;
            /* on attend un moment calme : au sol, apres au moins 0,8 s d'avertissement (au plus 3 s) */
            bool calm = m_player1->m_isOnGround && !m_player1->m_isShip && !m_player1->m_isBird && !m_player1->m_isDart && !m_player1->m_isSwing;
            if ((f->pendingT >= .8f && calm) || f->pendingT >= 3.f) {
                f->pending = false;
                this->hideWarn();
                this->askQuestion();
            }
        }
    }

    void resumeWithCountdown() {
        auto scene = CCScene::get();
        auto pause = scene ? scene->getChildByType<PauseLayer>(0) : nullptr;
        if (!scene || !pause) { if (pause) pause->onResume(nullptr); return; }
        auto cd = QDCountdown::create([]() {
            auto sc = CCScene::get();
            auto p = sc ? sc->getChildByType<PauseLayer>(0) : nullptr;
            if (p) p->onResume(nullptr);
        });
        if (cd) scene->addChild(cd, 1000); else pause->onResume(nullptr);
    }

    void askQuestion() {
        auto f = m_fields.self();
        f->asking = true;
        this->pauseGame(false);
        int qi = qdNext();
        auto layer = QuizLayer::create(qi, [this](bool right) {
            auto pause = CCScene::get() ? CCScene::get()->getChildByType<PauseLayer>(0) : nullptr;
            m_fields->asking = false;
            if (right || this->afterDeathMode() || !Mod::get()->getSettingValue<bool>("wrong-restart")) {
                this->resumeWithCountdown();
            } else {
                if (pause) pause->onRestart(nullptr);
                else this->resetLevel();
            }
        });
        if (layer) layer->show();
        else f->asking = false;
    }
};
