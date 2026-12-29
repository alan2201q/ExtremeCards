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
    CCLabelTTF* m_status = nullptr;
    CCMenuItemSpriteExtra *m_video = nullptr, *m_showcase = nullptr;
    std::string m_query;
    async::TaskHolder<web::WebResponse> m_list, m_detail, m_creators;

    static constexpr char const* API = "https://api.aredl.net/v2/api/aredl/levels";

    CCMenuItemSpriteExtra* button(std::string const& text, CCPoint pos, SEL_MenuHandler cb) {
        auto spr = ButtonSprite::create(" ", 80, true, "bigFont.fnt", "GJ_button_05.png", 26.f, .6f);
        auto txt = label(text, 11, 90);
        txt->setPosition(spr->getContentSize() / 2);
        spr->addChild(txt);
        auto item = CCMenuItemSpriteExtra::create(spr, this, cb);
        item->setPosition(pos);
        m_buttonMenu->addChild(item);
        return item;
    }

    void setEnabled(CCMenuItemSpriteExtra* item, bool on) {
        item->setEnabled(on);
        static_cast<ButtonSprite*>(item->getNormalImage())->setOpacity(on ? 255 : 70);
    }

    bool init() override {
        if (!Popup::init(460.f, 315.f)) return false;
        m_bgSprite->setVisible(false);
        this->setOpacity(220);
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
        m_video = button(tr(Txt::Video), {180, 20}, menu_selector(CollectionPopup::onVideo));
        m_showcase = button(tr(Txt::Showcase), {280, 20}, menu_selector(CollectionPopup::onShowcase));
        setEnabled(m_video, false);
        setEnabled(m_showcase, false);

        m_status = label(tr(Txt::Loading), 14, 400);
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
            card->place({230, 160}, depth, animate);
            next[i] = card;
        }
        for (auto& [_, card] : m_cards) card->leave();
        m_cards = std::move(next);
        m_status->setString(m_filtered.empty() && !m_levels.empty() ? tr(Txt::NoResults).c_str()
            : m_levels.empty() ? tr(Txt::Loading).c_str() : "");
        updateLinks();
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
        setEnabled(m_video, l && l->video.starts_with("https://"));
        setEnabled(m_showcase, l && overrideValue(l->levelID, "showcase").starts_with("https://"));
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
        if (auto l = current()) web::openLinkInBrowser(overrideValue(l->levelID, "showcase"));
    }

public:
    static CollectionPopup* create() {
        auto ret = new CollectionPopup();
        if (ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};
