// Quiz Dash v2 : le systeme d'etude du Dash du savoir (FlashTube) dans le vrai Geometry Dash.
// - panneau de question comme dans FlashTube : question en haut, reponses A / B / C colorees, bouton "Pas sur"
// - choix des cours dans les reglages, frequence, moment des questions
// - repetition espacee (boites de Leitner) + rattrapage des erreurs, maitrise par cours, objectif du jour
// - correction eclair apres chaque bonne reponse, correction detaillee apres une erreur
// - concours blanc chronometre depuis le menu principal (bouton "Revision")
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/binding/PauseLayer.hpp>
#include <Geode/ui/TextArea.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <cmath>
#include <cstdio>
#include <memory>
#include <algorithm>
#include <ctime>
#include <functional>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include "questions.hpp"

using namespace geode::prelude;

/* ====================================================================================
   Memoire d'etude (sauvegardee par Geode) : une boite de Leitner par question
   ==================================================================================== */
struct QDCard { int box = 0; int due = 0; int seen = 0; int wrong = 0; bool weak = false; };
static std::vector<QDCard> g_cards;
static bool g_loaded = false;
static std::vector<int> g_recent;   // dernieres questions posees (pour ne pas les reposer tout de suite)

static int qdToday() { return (int)(std::time(nullptr) / 86400); }
static std::mt19937& qdRng() { static std::mt19937 r{std::random_device{}()}; return r; }

static void qdLoad() {
    if (g_loaded) return;
    g_loaded = true;
    g_cards.assign(QD_COUNT, QDCard{});
    std::string s = Mod::get()->getSavedValue<std::string>("cards", "");
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ';')) {
        int i, b, d, n, w, k;
        if (std::sscanf(item.c_str(), "%d,%d,%d,%d,%d,%d", &i, &b, &d, &n, &w, &k) == 6 && i >= 0 && i < QD_COUNT)
            g_cards[i] = QDCard{b, d, n, w, k != 0};
    }
}
static void qdSave() {
    std::string s;
    for (int i = 0; i < QD_COUNT; i++) {
        auto const& c = g_cards[i];
        if (!c.seen) continue;
        s += fmt::format("{},{},{},{},{},{};", i, c.box, c.due, c.seen, c.wrong, c.weak ? 1 : 0);
    }
    Mod::get()->setSavedValue<std::string>("cards", s);
}
/* compteur du jour (objectif quotidien) */
static int qdDoneToday() {
    if (Mod::get()->getSavedValue<int>("day", 0) != qdToday()) return 0;
    return Mod::get()->getSavedValue<int>("done", 0);
}
static void qdCountToday() {
    int d = qdDoneToday() + 1;
    Mod::get()->setSavedValue<int>("day", qdToday());
    Mod::get()->setSavedValue<int>("done", d);
}
static const int QD_GAP[] = {0, 1, 2, 4, 8, 16};

/* resultat d'une reponse : met a jour la boite */
static void qdRecord(int qi, bool right, bool unsure) {
    qdLoad();
    auto& c = g_cards[qi];
    c.seen++;
    if (!right) { c.wrong++; c.box = 0; c.weak = true; c.due = qdToday(); }
    else if (unsure) { c.box = std::max(0, c.box); c.weak = true; c.due = qdToday() + 1; }
    else { c.box = std::min(5, c.box + 1); c.weak = false; c.due = qdToday() + QD_GAP[c.box]; }
    qdCountToday();
    qdSave();
}

/* cours choisis dans les reglages (aucun coche = tous) */
static bool qdDeckOn(int d) { return Mod::get()->getSettingValue<bool>(fmt::format("deck-{}", d)); }
static std::vector<int> qdPool() {
    std::vector<int> v;
    for (int i = 0; i < QD_COUNT; i++) if (qdDeckOn(QD_QUESTIONS[i].deck)) v.push_back(i);
    if (v.empty()) for (int i = 0; i < QD_COUNT; i++) v.push_back(i);
    return v;
}

/* choix de la prochaine question : d'abord le rattrapage (erreurs), puis ce qui est du, puis du neuf */
static int qdNext() {
    qdLoad();
    auto pool = qdPool();
    std::shuffle(pool.begin(), pool.end(), qdRng());
    int today = qdToday();
    auto recent = [](int i) { return std::find(g_recent.begin(), g_recent.end(), i) != g_recent.end(); };
    int pick = -1;
    for (int pass = 0; pass < 4 && pick < 0; pass++) {
        for (int i : pool) {
            if (recent(i)) continue;
            auto const& c = g_cards[i];
            bool ok = pass == 0 ? (c.weak && c.seen > 0)
                    : pass == 1 ? (c.seen > 0 && c.due <= today)
                    : pass == 2 ? (c.seen == 0)
                    : true;
            if (ok) { pick = i; break; }
        }
    }
    if (pick < 0) pick = pool.front();
    g_recent.push_back(pick);
    if (g_recent.size() > 12) g_recent.erase(g_recent.begin());
    return pick;
}

/* maitrise d'un cours : moyenne des boites (0 a 5) de ses questions, en % */
static int qdMastery(int deck) {
    qdLoad();
    int n = 0, sum = 0;
    for (int i = 0; i < QD_COUNT; i++) if (QD_QUESTIONS[i].deck == deck) { n++; sum += g_cards[i].box; }
    return n ? (int)std::round(100.0 * sum / (5.0 * n)) : -1;
}

/* ====================================================================================
   Panneau de question (meme forme que dans FlashTube)
   ==================================================================================== */
static const ccColor3B QD_LANE[3] = {{255, 93, 108}, {255, 210, 31}, {79, 195, 247}};
static const char* QD_LETTER[3] = {"A", "B", "C"};

struct QDAnswer { bool right; bool unsure; int qi; };

class QuizLayer : public FLAlertLayer {
protected:
    int m_qi = 0;
    int m_correct = 0;
    bool m_done = false;
    bool m_unsure = false;
    bool m_exam = false;
    std::vector<std::string> m_opts;
    CCLabelBMFont* m_unsureLbl = nullptr;
    CCLabelBMFont* m_timerLbl = nullptr;
    float m_timeLeft = -1.f;
    std::function<void(QDAnswer)> m_callback;

    void registerWithTouchDispatcher() override {
        CCTouchDispatcher::get()->addTargetedDelegate(this, -500, true);
    }
    void keyBackClicked() override {}

    bool init(int qi, bool exam, std::string const& header, float timeLimit, std::function<void(QDAnswer)> cb) {
        if (!this->initWithColor({0, 0, 0, 160})) return false;
        m_qi = qi;
        m_exam = exam;
        m_callback = std::move(cb);
        m_noElasticity = true;

        auto const& Q = QD_QUESTIONS[qi];
        auto win = CCDirector::get()->getWinSize();
        float W = 440.f, H = 250.f;
        CCPoint c = win / 2;

        m_mainLayer = CCLayer::create();
        this->addChild(m_mainLayer);

        /* fond bleu nuit arrondi, bordure claire (comme le panneau du couloir) */
        auto border = CCScale9Sprite::create("square02b_001.png", {0.f, 0.f, 80.f, 80.f});
        border->setContentSize({W + 6.f, H + 6.f});
        border->setColor({255, 255, 255});
        border->setOpacity(70);
        border->setPosition(c);
        m_mainLayer->addChild(border);
        auto bg = CCScale9Sprite::create("square02b_001.png", {0.f, 0.f, 80.f, 80.f});
        bg->setContentSize({W, H});
        bg->setColor({0, 0, 40});
        bg->setOpacity(225);
        bg->setPosition(c);
        m_mainLayer->addChild(bg);

        float top = c.y + H / 2;
        /* en-tete : cours (+ rattrapage / concours) */
        auto const& card = g_cards.size() ? g_cards[qi] : QDCard{};
        std::string head = header.empty() ? std::string(QD_DECKS[Q.deck]) : header;
        if (!exam && card.weak && card.seen > 0) head = "Rattrapage - " + head;
        auto hl = CCLabelBMFont::create(head.c_str(), "goldFont.fnt");
        hl->limitLabelWidth(W - 90.f, .55f, .2f);
        hl->setAnchorPoint({0.f, .5f});
        hl->setPosition({c.x - W / 2 + 14.f, top - 14.f});
        m_mainLayer->addChild(hl);

        if (timeLimit > 0.f) {
            m_timeLeft = timeLimit;
            m_timerLbl = CCLabelBMFont::create("", "bigFont.fnt");
            m_timerLbl->setScale(.4f);
            m_timerLbl->setAnchorPoint({1.f, .5f});
            m_timerLbl->setPosition({c.x + W / 2 - 14.f, top - 14.f});
            m_mainLayer->addChild(m_timerLbl);
            this->scheduleUpdate();
        }

        /* question */
        auto qText = SimpleTextArea::create(fmt::format("? {}", Q.q), "chatFont.fnt", .62f, W - 28.f);
        qText->setAlignment(kCCTextAlignmentLeft);
        float maxH = 58.f, qh = qText->getContentSize().height;
        if (qh > maxH) qText->setScale(maxH / qh);
        float qhs = std::min(qh, maxH);
        qText->setAnchorPoint({0.f, 1.f});
        qText->setPosition({c.x - W / 2 + 14.f, top - 28.f});
        m_mainLayer->addChild(qText);

        /* 3 reponses : la bonne + 2 pieges, dans un ordre aleatoire */
        std::vector<int> wrong = {0, 1, 2};
        std::shuffle(wrong.begin(), wrong.end(), qdRng());
        m_opts = {Q.ok, Q.ko[wrong[0]], Q.ko[wrong[1]]};
        std::vector<int> order = {0, 1, 2};
        std::shuffle(order.begin(), order.end(), qdRng());

        m_buttonMenu = CCMenu::create();
        m_buttonMenu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_buttonMenu);

        float bw = W - 28.f, bh = 38.f, y0 = top - 28.f - qhs - 8.f - bh / 2;
        for (int i = 0; i < 3; i++) {
            int oi = order[i];
            if (oi == 0) m_correct = i;
            auto node = CCNode::create();
            node->setContentSize({bw, bh});
            auto box = CCScale9Sprite::create("square02b_001.png", {0.f, 0.f, 80.f, 80.f});
            box->setContentSize({bw, bh});
            box->setColor({255, 255, 255});
            box->setOpacity(18);
            box->setPosition({bw / 2, bh / 2});
            node->addChild(box);
            auto bar = CCLayerColor::create({QD_LANE[i].r, QD_LANE[i].g, QD_LANE[i].b, 255}, 4.f, bh - 6.f);
            bar->setPosition({2.f, 3.f});
            node->addChild(bar);
            auto letter = CCLabelBMFont::create(QD_LETTER[i], "bigFont.fnt");
            letter->setScale(.55f);
            letter->setColor(QD_LANE[i]);
            letter->setPosition({20.f, bh / 2});
            node->addChild(letter);
            auto txt = SimpleTextArea::create(m_opts[oi], "chatFont.fnt", .5f, bw - 50.f);
            float th = txt->getContentSize().height;
            if (th > bh - 4.f) txt->setScale((bh - 4.f) / th);
            txt->setAnchorPoint({0.f, .5f});
            txt->setPosition({36.f, bh / 2});
            node->addChild(txt);
            auto btn = CCMenuItemSpriteExtra::create(node, this, menu_selector(QuizLayer::onAnswer));
            btn->setTag(i);
            btn->setPosition({c.x, y0 - i * (bh + 5.f)});
            m_buttonMenu->addChild(btn);
        }

        /* bouton « Pas sur » (la question reviendra plus vite, meme si la reponse est juste) */
        float by = c.y - H / 2 + 16.f;
        if (!exam && Mod::get()->getSettingValue<bool>("unsure-button")) {
            m_unsureLbl = CCLabelBMFont::create("Pas sur(e) ?", "bigFont.fnt");
            m_unsureLbl->setScale(.38f);
            auto ub = CCMenuItemSpriteExtra::create(m_unsureLbl, this, menu_selector(QuizLayer::onUnsure));
            ub->setPosition({c.x - W / 2 + 70.f, by});
            m_buttonMenu->addChild(ub);
        }
        auto hint = CCLabelBMFont::create(exam ? "Concours blanc : pas de correction avant la fin" : "Touche la bonne reponse", "chatFont.fnt");
        hint->setScale(.45f);
        hint->setOpacity(150);
        hint->setAnchorPoint({1.f, .5f});
        hint->setPosition({c.x + W / 2 - 14.f, by});
        m_mainLayer->addChild(hint);

        this->setTouchEnabled(true);
        this->setKeypadEnabled(true);
        geode::cocos::handleTouchPriority(this);
        return true;
    }

    void update(float dt) override {
        if (m_done || m_timeLeft < 0.f) return;
        m_timeLeft -= dt;
        if (m_timerLbl) m_timerLbl->setString(fmt::format("{}s", std::max(0, (int)std::ceil(m_timeLeft))).c_str());
        if (m_timeLeft <= 0.f) this->finish(-1);   // temps ecoule = faux
    }

    void onUnsure(CCObject*) {
        m_unsure = !m_unsure;
        if (m_unsureLbl) m_unsureLbl->setColor(m_unsure ? ccColor3B{255, 225, 77} : ccColor3B{255, 255, 255});
    }

    void closeMe() {
        this->unscheduleUpdate();
        this->setKeypadEnabled(false);
        this->setTouchEnabled(false);
        this->removeFromParentAndCleanup(true);
    }

    void onAnswer(CCObject* sender) { this->finish(sender->getTag()); }

    void finish(int choice) {
        if (m_done) return;
        m_done = true;
        QDAnswer a{choice == m_correct, m_unsure, m_qi};
        auto cb = m_callback;
        this->retain();
        this->closeMe();
        if (cb) cb(a);
        this->release();
    }

public:
    static QuizLayer* create(int qi, bool exam, std::string const& header, float timeLimit, std::function<void(QDAnswer)> cb) {
        auto ret = new QuizLayer();
        if (ret->init(qi, exam, header, timeLimit, std::move(cb))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

/* correction detaillee (apres une erreur ou un « pas sur ») */
static void qdShowCorrection(int qi, bool right, std::function<void()> then) {
    auto const& Q = QD_QUESTIONS[qi];
    std::string msg = fmt::format("<cg>Bonne reponse :</c> {}", Q.ok);
    if (Q.ex && Q.ex[0]) msg += fmt::format("\n\n<cy>Pourquoi :</c> {}", Q.ex);
    createQuickPopup(right ? "C'etait bien ca" : "Mauvaise reponse", msg, "OK", nullptr, 420.f, [then](FLAlertLayer*, bool) {
        if (then) then();
    });
}

/* ====================================================================================
   Correction eclair pendant le jeu (bandeau vert en haut a gauche, 3,5 s)
   ==================================================================================== */
static void qdFlash(CCNode* parent, int qi) {
    if (!parent || !Mod::get()->getSettingValue<bool>("show-correction")) return;
    auto const& Q = QD_QUESTIONS[qi];
    auto win = CCDirector::get()->getWinSize();
    float W = 220.f;
    auto node = CCNode::create();
    auto txt = SimpleTextArea::create(fmt::format("Bonne reponse : {}{}", Q.ok, (Q.ex && Q.ex[0]) ? fmt::format("\n{}", Q.ex) : std::string()), "chatFont.fnt", .45f, W - 16.f);
    float th = std::min(txt->getContentSize().height, 90.f);
    if (txt->getContentSize().height > 90.f) txt->setScale(90.f / txt->getContentSize().height);
    auto bg = CCScale9Sprite::create("square02b_001.png", {0.f, 0.f, 80.f, 80.f});
    bg->setContentSize({W, th + 14.f});
    bg->setColor({0, 40, 24});
    bg->setOpacity(220);
    bg->setAnchorPoint({0.f, 1.f});
    node->addChild(bg);
    txt->setAnchorPoint({0.f, 1.f});
    txt->setPosition({8.f, -7.f});
    node->addChild(txt);
    node->setPosition({8.f, win.height - 30.f});
    parent->addChild(node, 1001);
    node->runAction(CCSequence::create(CCDelayTime::create(3.5f), CCRemoveSelf::create(), nullptr));
}

/* ====================================================================================
   Compte a rebours avant de reprendre (on ne repart jamais d'un coup)
   ==================================================================================== */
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

/* ====================================================================================
   Concours blanc : N questions chronometrees, note sur 20, bilan par cours
   ==================================================================================== */
struct QDExam {
    std::vector<int> qs;
    std::vector<QDAnswer> res;
    size_t i = 0;
};
static void qdExamStep(std::shared_ptr<QDExam> ex);
static void qdExamEnd(std::shared_ptr<QDExam> ex) {
    int ok = 0;
    for (auto const& a : ex->res) if (a.right) ok++;
    int n = (int)ex->res.size();
    float note = n ? 20.f * ok / n : 0.f;
    int best = Mod::get()->getSavedValue<int>("exam-best", 0);
    int note10 = (int)std::round(note * 10.f);
    if (note10 > best) Mod::get()->setSavedValue<int>("exam-best", note10);
    std::string msg = fmt::format("<cy>Note : {:.1f} / 20</c>  ({} / {})\nMeilleure note : {:.1f} / 20\n", note, ok, n, std::max(best, note10) / 10.f);
    int shown = 0;
    for (auto const& a : ex->res) {
        if (a.right || shown >= 4) continue;
        auto const& Q = QD_QUESTIONS[a.qi];
        msg += fmt::format("\n<cr>{}</c> -> <cg>{}</c>", Q.q, Q.ok);
        shown++;
    }
    if (n - ok > shown) msg += fmt::format("\n... et {} autre(s) erreur(s), elles reviendront en rattrapage.", n - ok - shown);
    createQuickPopup("Concours blanc termine", msg, "OK", nullptr, 440.f, [](FLAlertLayer*, bool) {});
}
static void qdExamStep(std::shared_ptr<QDExam> ex) {
    if (ex->i >= ex->qs.size()) { qdExamEnd(ex); return; }
    int qi = ex->qs[ex->i];
    float tl = (float)std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("exam-time"), 5, 120);
    auto layer = QuizLayer::create(qi, true, fmt::format("Concours blanc {}/{} - {}", ex->i + 1, ex->qs.size(), QD_DECKS[QD_QUESTIONS[qi].deck]), tl, [ex](QDAnswer a) {
        qdRecord(a.qi, a.right, false);
        ex->res.push_back(a);
        ex->i++;
        qdExamStep(ex);
    });
    if (layer) layer->show();
}
static void qdStartExam() {
    qdLoad();
    auto pool = qdPool();
    std::shuffle(pool.begin(), pool.end(), qdRng());
    int n = (int)std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("exam-count"), 5, 40);
    auto ex = std::make_shared<QDExam>();
    for (int i = 0; i < n && i < (int)pool.size(); i++) ex->qs.push_back(pool[i]);
    qdExamStep(ex);
}

/* ====================================================================================
   Ecran « Revision » (menu principal) : objectif du jour, maitrise par cours, concours blanc
   ==================================================================================== */
class StudyLayer : public FLAlertLayer {
protected:
    void registerWithTouchDispatcher() override {
        CCTouchDispatcher::get()->addTargetedDelegate(this, -500, true);
    }
    void keyBackClicked() override { this->closeMe(); }

    bool init() {
        if (!this->initWithColor({0, 0, 0, 150})) return false;
        m_noElasticity = true;
        qdLoad();
        auto win = CCDirector::get()->getWinSize();
        float W = 440.f, H = 280.f;
        CCPoint c = win / 2;
        m_mainLayer = CCLayer::create();
        this->addChild(m_mainLayer);
        auto bg = CCScale9Sprite::create("GJ_square01.png", {0.f, 0.f, 80.f, 80.f});
        bg->setContentSize({W, H});
        bg->setPosition(c);
        m_mainLayer->addChild(bg);

        auto title = CCLabelBMFont::create("Revision - Quiz Dash", "goldFont.fnt");
        title->setScale(.8f);
        title->setPosition({c.x, c.y + H / 2 - 22.f});
        m_mainLayer->addChild(title);

        int goal = (int)std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("daily-goal"), 5, 200);
        int done = qdDoneToday();
        int seen = 0, mastered = 0, weak = 0;
        for (auto const& cd : g_cards) { if (cd.seen) seen++; if (cd.box >= 4) mastered++; if (cd.weak && cd.seen) weak++; }
        auto info = CCLabelBMFont::create(fmt::format("Objectif du jour : {} / {}{}   |   Vues : {} / {}   |   Maitrisees : {}   |   A rattraper : {}",
            done, goal, done >= goal ? " (atteint !)" : "", seen, QD_COUNT, mastered, weak).c_str(), "chatFont.fnt");
        info->limitLabelWidth(W - 30.f, .55f, .2f);
        info->setPosition({c.x, c.y + H / 2 - 46.f});
        m_mainLayer->addChild(info);

        /* maitrise par cours (cours choisis en couleur, les autres grises) */
        float x0 = c.x - W / 2 + 22.f, y = c.y + H / 2 - 68.f;
        for (int d = 0; d < QD_NDECKS; d++) {
            int m = qdMastery(d);
            if (m < 0) continue;
            int col = d % 2, row = d / 2;
            float x = x0 + col * (W / 2 - 10.f), yy = y - row * 17.f;
            auto l = CCLabelBMFont::create(fmt::format("{} : {}%", QD_DECKS[d], m).c_str(), "chatFont.fnt");
            l->setAnchorPoint({0.f, .5f});
            l->limitLabelWidth(W / 2 - 80.f, .5f, .2f);
            l->setPosition({x, yy});
            l->setColor(qdDeckOn(d) ? ccColor3B{255, 255, 255} : ccColor3B{130, 130, 130});
            m_mainLayer->addChild(l);
            auto barBg = CCLayerColor::create({0, 0, 0, 120}, 60.f, 6.f);
            barBg->setPosition({x + W / 2 - 80.f, yy - 3.f});
            m_mainLayer->addChild(barBg);
            auto bar = CCLayerColor::create({125, 255, 58, 255}, 60.f * m / 100.f, 6.f);
            bar->setPosition({x + W / 2 - 80.f, yy - 3.f});
            m_mainLayer->addChild(bar);
        }

        m_buttonMenu = CCMenu::create();
        m_buttonMenu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_buttonMenu);
        int best = Mod::get()->getSavedValue<int>("exam-best", 0);
        auto b1 = CCMenuItemSpriteExtra::create(ButtonSprite::create(fmt::format("Concours blanc ({:.1f}/20)", best / 10.f).c_str(), "goldFont.fnt", "GJ_button_01.png", .7f), this, menu_selector(StudyLayer::onExam));
        b1->setPosition({c.x - 85.f, c.y - H / 2 + 26.f});
        m_buttonMenu->addChild(b1);
        auto b2 = CCMenuItemSpriteExtra::create(ButtonSprite::create("Reglages", "goldFont.fnt", "GJ_button_04.png", .7f), this, menu_selector(StudyLayer::onSettings));
        b2->setPosition({c.x + 75.f, c.y - H / 2 + 26.f});
        m_buttonMenu->addChild(b2);
        auto b3 = CCMenuItemSpriteExtra::create(ButtonSprite::create("OK", "goldFont.fnt", "GJ_button_02.png", .7f), this, menu_selector(StudyLayer::onClose));
        b3->setPosition({c.x + 165.f, c.y - H / 2 + 26.f});
        m_buttonMenu->addChild(b3);

        auto tip = CCLabelBMFont::create("Choix des cours, frequence et moment des questions : bouton Reglages", "chatFont.fnt");
        tip->setScale(.45f);
        tip->setOpacity(160);
        tip->setPosition({c.x, c.y - H / 2 + 50.f});
        m_mainLayer->addChild(tip);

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
    void onClose(CCObject*) { this->closeMe(); }
    void onExam(CCObject*) { this->closeMe(); qdStartExam(); }
    void onSettings(CCObject*) { geode::openSettingsPopup(Mod::get()); }

public:
    static StudyLayer* create() {
        auto ret = new StudyLayer();
        if (ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};

/* bouton « Revision » dans le menu principal */
class $modify(QDMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        auto spr = ButtonSprite::create("Revision", "goldFont.fnt", "GJ_button_01.png", .8f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(QDMenuLayer::onStudy));
        btn->setID("study-button"_spr);
        if (auto menu = this->getChildByID("bottom-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        } else {
            auto m = CCMenu::create();
            auto win = CCDirector::get()->getWinSize();
            m->setPosition({win.width / 2, 30.f});
            m->addChild(btn);
            this->addChild(m, 10);
        }
        return true;
    }
    void onStudy(CCObject*) {
        if (auto l = StudyLayer::create()) l->show();
    }
};

/* ====================================================================================
   Questions dans les niveaux
   ==================================================================================== */
class $modify(QuizPlayLayer, PlayLayer) {
    struct Fields {
        float next = -1.f;
        bool asking = false;
        bool pending = false;
        float pendingT = 0.f;
        int resets = 0;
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
        f->next = (std::floor(pct / iv) + 1.f) * iv;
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
            bool calm = m_player1->m_isOnGround && !m_player1->m_isShip && !m_player1->m_isBird && !m_player1->m_isDart && !m_player1->m_isSwing;
            if ((f->pendingT >= .8f && calm) || f->pendingT >= 3.f) {
                f->pending = false;
                this->hideWarn();
                this->askQuestion();
            }
        }
    }

    void resumeWithCountdown(int qi, bool flash) {
        auto scene = CCScene::get();
        auto pause = scene ? scene->getChildByType<PauseLayer>(0) : nullptr;
        if (!scene || !pause) { if (pause) pause->onResume(nullptr); return; }
        auto cd = QDCountdown::create([this, qi, flash]() {
            auto sc = CCScene::get();
            auto p = sc ? sc->getChildByType<PauseLayer>(0) : nullptr;
            if (p) p->onResume(nullptr);
            if (flash) qdFlash(this, qi);
        });
        if (cd) scene->addChild(cd, 1000); else pause->onResume(nullptr);
    }

    void askQuestion() {
        auto f = m_fields.self();
        f->asking = true;
        this->pauseGame(false);
        int qi = qdNext();
        auto layer = QuizLayer::create(qi, false, "", -1.f, [this](QDAnswer a) {
            qdRecord(a.qi, a.right, a.unsure);
            m_fields->asking = false;
            bool restart = !a.right && !this->afterDeathMode() && Mod::get()->getSettingValue<bool>("wrong-restart");
            if (a.right && !a.unsure) { this->resumeWithCountdown(a.qi, true); return; }
            int qi2 = a.qi;
            qdShowCorrection(qi2, a.right, [this, restart, qi2]() {
                if (restart) {
                    auto pause = CCScene::get() ? CCScene::get()->getChildByType<PauseLayer>(0) : nullptr;
                    if (pause) pause->onRestart(nullptr); else this->resetLevel();
                } else this->resumeWithCountdown(qi2, false);
            });
        });
        if (layer) layer->show();
        else f->asking = false;
    }
};
