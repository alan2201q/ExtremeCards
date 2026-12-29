#include "CollectionPopup.hpp"
#include <Geode/modify/LevelSearchLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

static CCMenu* demonMenu(CCObject* target, SEL_MenuHandler callback) {
    auto icon = CCSprite::createWithSpriteFrameName("difficulty_10_btn_001.png");
    icon->setScale(.9f);
    auto button = CCMenuItemSpriteExtra::create(icon, target, callback);
    auto menu = CCMenu::createWithItem(button);
    auto win = CCDirector::get()->getWinSize();
    menu->setPosition({win.width - 32.f, 32.f});
    menu->setID("cards-menu"_spr);
    return menu;
}

struct $modify(CardsSearchLayer, LevelSearchLayer) {
    bool init(int type) {
        if (!LevelSearchLayer::init(type)) return false;
        this->addChild(demonMenu(this, menu_selector(CardsSearchLayer::onCards)), 10);
        return true;
    }
    void onCards(CCObject*) { CollectionPopup::create()->show(); }
};

struct $modify(CardsPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        this->addChild(demonMenu(this, menu_selector(CardsPauseLayer::onCards)), 10);
    }
    void onCards(CCObject*) { CollectionPopup::create()->show(); }
};
