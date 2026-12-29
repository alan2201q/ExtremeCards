#pragma once
#include "Card.hpp"
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>

class CollectionPopup : public geode::Popup {
    std::vector<Level> m_levels;
    std::vector<int> m_filtered;
    std::map<int, Ref<CardNode>> m_cards;
    int m_index = 0;
    CCNode* m_stage = nullptr;
    CCLabelBMFont* m_status = nullptr;
    CCNode *m_back = nullptr, *m_videoFace = nullptr, *m_showFace = nullptr;
    int m_shownArt = 0;
    CCMenuItemSpriteExtra *m_video = nullptr, *m_showcase = nullptr;
    std::string m_query;
    async::TaskHolder<web::WebResponse> m_list, m_detail, m_creators;

    static constexpr char const* API = "https://api.aredl.net/v2/api/aredl/levels";

    CCMenuItemSpriteExtra* button(CCNode*& face, CCPoint pos, SEL_MenuHandler cb) {
        face = CCNode::create();
        face->setContentSize({112, 30});
        auto item = CCMenuItemSpriteExtra::create(face, this, cb);
        item->setPosition(pos);
        m_buttonMenu->addChild(item);
        return item;
    }

    void paint(CCNode* face, CCMenuItemSpriteExtra* item, Txt key, bool on) {
        face->removeAllChildren();
        ccColor3B accent {110, 118, 140};
        std::string font = "bigFont.fnt";
        if (auto l = current()) {
            font = fontFor(*l);
            auto it = artCache().find(l->levelID);
            if (it != artCache().end()) accent = it->second.accent;
        }
        auto glow = roundRect(112, 30, 15, rgba(accent, on ? .35f : .1f), 1.4f, rgba(accent, on ? 1.f : .3f));
        glow->setPosition({56, 15});
        face->addChild(glow);
        auto shine = roundRect(100, 9, 4, ccc4f(1, 1, 1, on ? .16f : .05f));
        shine->setPosition({56, 22});
        face->addChild(shine);
        auto label = text(tr(key), font, 14, 98);
        label->setPosition({56, 15});
        face->addChild(label);
        item->setEnabled(on);
    }

    // Full screen blurred art of the selected level, cross-fading with a slow zoom
    void updateTheme() {
        updateLinks();
        auto l = current();
        if (!l || l->levelID == m_shownArt) return;
        auto it = artCache().find(l->levelID);
        if (it == artCache().end()) return;
        m_shownArt = l->levelID;
        if (m_back->getChildrenCount()) for (auto old : CCArrayExt<CCSprite*>(m_back->getChildren())) {
            old->stopAllActions();
            old->runAction(CCSequence::create(CCDelayTime::create(.5f), CCRemoveSelf::create(), nullptr));
        }
        auto win = CCDirector::get()->getWinSize();
        auto spr = CCSprite::createWithTexture(it->second.blur);
        auto size = spr->getContentSize();
        float scale = std::max(win.width / size.width, win.height / size.height) * 1.02f;
        spr->setScale(scale);
        spr->setPosition(win / 2);
        spr->setOpacity(0);
        spr->runAction(CCFadeTo::create(.5f, 255));
        spr->runAction(CCRepeatForever::create(CCSequence::create(
            CCEaseSineInOut::create(CCScaleTo::create(6.f, scale * 1.14f)),
            CCEaseSineInOut::create(CCScaleTo::create(6.f, scale)), nullptr)));
        m_back->addChild(spr, static_cast<int>(m_back->getChildrenCount()));
    }

    bool init() override {
        if (!Popup::init(460.f, 315.f)) return false;
        m_bgSprite->setVisible(false);
        this->setOpacity(235);
        // Rebuild cached art if the blur setting changed
        static int64_t lastBlur = -1;
        auto blur = Mod::get()->getSettingValue<int64_t>("blur");
        if (blur != lastBlur) { artCache().clear(); lastBlur = blur; }
        m_back = CCNode::create();
        this->addChild(m_back, 0);
        auto dim = CCLayerColor::create({0, 0, 0, 115});
        this->addChild(dim, 0);
        this->reorderChild(m_mainLayer, 1);
        m_closeBtn->setPosition({18, 292});
        m_stage = CCNode::create();
        m_mainLayer->addChild(m_stage, 1);
        m_buttonMenu->setZOrder(10);

        auto input = TextInput::create(220.f, tr(Txt::Search));
        input->setPosition({230, 298});
        input->setScale(.8f);
        input->setCommonFilter(CommonFilter::Any);
        input->setCallback([this](std::string const& q) { m_query = q; filter(); });
        m_mainLayer->addChild(input, 11);

        for (int dir : {-1, 1}) {
            auto arrow = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
            arrow->setFlipX(dir > 0);
            arrow->setScale(.8f);
            auto item = CCMenuItemSpriteExtra::create(arrow, this, menu_selector(CollectionPopup::onArrow));
            item->setTag(dir);
            item->setPosition({230.f + dir * 185.f, 160});
            m_buttonMenu->addChild(item);
        }
        m_video = button(m_videoFace, {170, 22}, menu_selector(CollectionPopup::onVideo));
        m_showcase = button(m_showFace, {290, 22}, menu_selector(CollectionPopup::onShowcase));
        updateLinks();

        m_status = CCLabelBMFont::create(tr(Txt::Loading).c_str(), "bigFont.fnt");
        m_status->setScale(.5f);
        m_status->setPosition({230, 160});
        m_mainLayer->addChild(m_status, 5);
        fetchList();
        return true;
    }

    void fetchList() {
        auto cached = parseList(Mod::get()->getSavedValue<matjson::Value>("list-cache"));
        if (!cached.empty()) { m_levels = std::move(cached); filter(); }
        m_list.spawn(web::WebRequest().timeout(std::chrono::seconds(30)).get(API), [this](web::WebResponse res) {
            auto json = res.json();
            std::vector<Level> fresh;
            if (res.ok() && json.isOk()) fresh = parseList(json.unwrap());
            if (fresh.empty()) {
                if (m_levels.empty()) m_status->setString(tr(Txt::Error).c_str());
                return;
            }
            Mod::get()->setSavedValue("list-cache", json.unwrap());
            clearCards();
            m_levels = std::move(fresh);
            filter();
        });
    }

    void clearCards() {
        for (auto& [_, card] : m_cards) card->removeFromParent();
        m_cards.clear();
    }

    void filter() {
        auto query = utils::string::toLower(m_query);
        m_filtered.clear();
        for (int i = 0; i < static_cast<int>(m_levels.size()); ++i)
            if (utils::string::toLower(m_levels[i].name).find(query) != std::string::npos)
                m_filtered.push_back(i);
        m_index = 0;
        layout(true);
    }

    Level* current() {
        return m_filtered.empty() ? nullptr : &m_levels[m_filtered[m_index]];
    }

    void layout(bool animate) {
        int count = std::min<int>(5, m_filtered.size());
        std::map<int, Ref<CardNode>> next;
        for (int depth = count - 1; depth >= 0; --depth) {
            int i = m_filtered[(m_index + depth) % m_filtered.size()];
            Ref<CardNode> card;
            bool fresh = !m_cards.contains(i);
            if (fresh) {
                card = CardNode::create(m_levels[i]);
                card->place({230, 160}, 4, false);
                m_stage->addChild(card);
            } else {
                card = m_cards[i];
                m_cards.erase(i);
            }
            card->refresh(m_levels[i]);
            m_stage->reorderChild(card, 10 - depth);
            card->onArt = [this] { updateTheme(); };
            card->place({230, 160}, depth, animate);
            next[i] = card;
        }
        for (auto& [_, card] : m_cards) card->leave();
        m_cards = std::move(next);
        m_status->setString(m_filtered.empty() && !m_levels.empty() ? tr(Txt::NoResults).c_str()
            : m_levels.empty() ? tr(Txt::Loading).c_str() : "");
        updateTheme();
        // Debounce so fast browsing does not hit the AREDL rate limit
        this->stopActionByTag(77);
        auto wait = CCSequence::create(CCDelayTime::create(.4f),
            CCCallFunc::create(this, callfunc_selector(CollectionPopup::fetchDetail)), nullptr);
        wait->setTag(77);
        this->runAction(wait);
    }

    void redraw(int i) {
        if (m_cards.contains(i)) m_cards[i]->refresh(m_levels[i]);
        updateLinks();
    }

    void fetchDetail() {
        if (!current()) return;
        int i = m_filtered[m_index];
        auto uuid = m_levels[i].uuid;
        // uuid check: the list may be replaced while a request is in flight
        auto valid = [this, i, uuid] { return i < static_cast<int>(m_levels.size()) && m_levels[i].uuid == uuid; };
        if (!m_levels[i].detailed) {
            m_detail.spawn(web::WebRequest().get(fmt::format("{}/{}", API, uuid)), [this, i, valid](web::WebResponse res) {
                auto json = res.json();
                if (!res.ok() || !json.isOk() || !valid()) return;
                parseDetail(m_levels[i], json.unwrap());
                redraw(i);
            });
        }
        if (!m_levels[i].creditsLoaded) {
            m_creators.spawn(web::WebRequest().get(fmt::format("{}/{}/creators", API, uuid)), [this, i, valid](web::WebResponse res) {
                auto json = res.json();
                if (!res.ok() || !json.isOk() || !valid()) return;
                parseCreators(m_levels[i], json.unwrap());
                redraw(i);
            });
        }
    }

    void updateLinks() {
        auto l = current();
        paint(m_videoFace, m_video, Txt::Video, l && l->video.starts_with("https://"));
        paint(m_showFace, m_showcase, Txt::Showcase, l != nullptr);
    }

    // Exact link if set in overrides.json, otherwise a YouTube search for the showcase
    static std::string showcaseURL(Level const& l) {
        auto url = overrideValue(l, "showcase");
        if (url.starts_with("https://")) return url;
        url = "https://www.youtube.com/results?search_query=";
        for (unsigned char c : l.name + " geometry dash showcase")
            url += std::isalnum(c) ? std::string(1, c) : fmt::format("%{:02X}", c);
        return url;
    }

    void onArrow(CCObject* sender) {
        int n = m_filtered.size();
        if (n < 2) return;
        m_index = (m_index + sender->getTag() + n) % n;
        layout(true);
    }
    void onVideo(CCObject*) {
        if (auto l = current()) web::openLinkInBrowser(l->video);
    }
    void onShowcase(CCObject*) {
        if (auto l = current()) web::openLinkInBrowser(showcaseURL(*l));
    }

public:
    static CollectionPopup* create() {
        auto ret = new CollectionPopup();
        if (ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};
