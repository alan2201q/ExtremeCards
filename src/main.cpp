#include "CollectionPopup.hpp"
#include <Geode/modify/LevelSearchLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

static CCMenu* demonMenu(CCObject* target, SEL_MenuHandler callback) {
    auto icon = CCSprite::createWithSpriteFrameName("diffIcon_10_btn_001.png");
    icon->setScale(.9f);
    auto button = CCMenuItemSpriteExtra::create(icon, target, callback);
    auto caption = CCLabelBMFont::create(tr(Txt::Collection).c_str(), "bigFont.fnt");
    caption->setScale(.3f);
    caption->setPosition({button->getContentSize().width / 2, -3});
    button->addChild(caption);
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
