#pragma once
#include "Data.hpp"
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>

constexpr float CW = 160.f, CH = 230.f;

struct Art { Ref<CCTexture2D> texture; ccColor3B accent; };
inline std::map<int, Art>& artCache() { static auto* c = new std::map<int, Art>(); return *c; }

inline CCDrawNode* roundRect(float w, float h, float r, ccColor4F fill, float border = 0.f, ccColor4F line = {0,0,0,0}) {
    std::vector<CCPoint> pts;
    float cx[4] = {w/2-r, -w/2+r, -w/2+r, w/2-r};
    float cy[4] = {h/2-r, h/2-r, -h/2+r, -h/2+r};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i <= 6; ++i) {
            float a = (c * 90.f + i * 15.f) * 3.14159265f / 180.f;
            pts.push_back({cx[c] + r * cosf(a), cy[c] + r * sinf(a)});
        }
    auto node = CCDrawNode::create();
    node->drawPolygon(pts.data(), pts.size(), fill, border, line);
    return node;
}

inline CCLabelTTF* label(std::string const& text, float size, float maxWidth, ccColor3B color = {255,255,255}) {
    auto l = CCLabelTTF::create(text.c_str(), "Arial", size);
    l->setColor(color);
    if (l->getContentSize().width > maxWidth) l->setScale(maxWidth / l->getContentSize().width);
    return l;
}

class CardNode : public CCNode {
    CCNode* m_body = nullptr;
    CCNode* m_art = nullptr;
    CCNode* m_info = nullptr;
    CCDrawNode* m_frame = nullptr;
    CCLayerColor* m_shade = nullptr;
    async::TaskHolder<web::WebResponse> m_image;
    Level m_level;
    int m_stage = 0;
    bool m_hasArt = false, m_busy = false;

    std::string nextURL() {
        auto id = m_level.levelID;
        if (m_stage == 0) {
            ++m_stage;
            bool full = Loader::get()->isModLoaded("cdc.level_thumbnails");
            return fmt::format("https://levelthumbs.prevter.me/thumbnail/{}{}", id, full ? "" : "/small");
        }
        if (m_stage == 1) {
            ++m_stage;
            return fmt::format("https://levelthumbs.prevter.me/thumbnail/{}/small", id);
        }
        auto yt = youtubeID(m_level.video);
        if (m_stage == 2 && !yt.empty()) {
            ++m_stage;
            return fmt::format("https://img.youtube.com/vi/{}/hqdefault.jpg", yt);
        }
        return "";
    }

    void load() {
        if (m_hasArt || m_busy) return;
        auto it = artCache().find(m_level.levelID);
        if (it != artCache().end()) return showArt(it->second);
        auto url = nextURL();
        if (url.empty()) return;
        m_busy = true;
        m_image.spawn(web::WebRequest().timeout(std::chrono::seconds(15)).get(url), [this](web::WebResponse res) {
            m_busy = false;
            if (res.ok() && decode(res.data())) return;
            // Start the next fallback outside this callback
            Loader::get()->queueInMainThread([self = Ref(this)] { self->load(); });
        });
    }

    bool decode(ByteVector const& bytes) {
        if (bytes.size() < 12) return false;
        auto format = bytes[0] == 'R' ? CCImage::kFmtWebp : bytes[0] == 0x89 ? CCImage::kFmtPng : CCImage::kFmtJpg;
        auto image = new CCImage();
        bool ok = image->initWithImageData(const_cast<uint8_t*>(bytes.data()), bytes.size(), format);
        auto texture = new CCTexture2D();
        ok = ok && texture->initWithImage(image);
        if (ok) {
            // Average color of the thumbnail gives each card its accent
            auto px = image->getData();
            int step = image->hasAlpha() ? 4 : 3;
            long total = static_cast<long>(image->getWidth()) * image->getHeight();
            long r = 0, g = 0, b = 0, n = 0;
            for (long i = 0; i < total; i += 97) {
                r += px[i*step]; g += px[i*step+1]; b += px[i*step+2]; ++n;
            }
            n = std::max(n, 1L);
            float boost = 210.f / std::max({r/n, g/n, b/n, 1L});
            auto ch = [&](long v) { return static_cast<GLubyte>(std::min(255.f, v / n * boost)); };
            Art art { texture, {ch(r), ch(g), ch(b)} };
            if (artCache().size() > 24) artCache().clear();
            artCache()[m_level.levelID] = art;
            showArt(art);
        }
        texture->release();
        image->release();
        return ok;
    }

    CCClippingNode* crop(CCTexture2D* tex, float w, float h, float r, GLubyte opacity) {
        auto clip = CCClippingNode::create(roundRect(w, h, r, ccc4f(1,1,1,1)));
        auto spr = CCSprite::createWithTexture(tex);
        auto size = spr->getContentSize();
        spr->setScale(std::max(w / size.width, h / size.height));
        spr->setOpacity(opacity);
        clip->addChild(spr);
        return clip;
    }

    void showArt(Art const& art) {
        m_hasArt = true;
        m_art->removeAllChildren();
        m_art->addChild(crop(art.texture, CW - 6, CH - 6, 10, 45));
        auto main = crop(art.texture, 146, 104, 7, 255);
        main->setPosition({0, 24});
        m_art->addChild(main);
        drawFrame(art.accent);
    }

    void drawFrame(ccColor3B c) {
        m_frame->removeAllChildren();
        auto f = ccc4FFromccc3B(c);
        for (int i = 3; i >= 1; --i)
            m_frame->addChild(roundRect(CW + i*4, CH + i*4, 12 + i*2, ccc4f(f.r, f.g, f.b, .06f)));
        m_frame->addChild(roundRect(CW, CH, 12, ccc4f(0,0,0,0), 1.4f, ccc4f(f.r, f.g, f.b, 1)));
        m_frame->addChild(roundRect(CW - 8, CH - 8, 9, ccc4f(0,0,0,0), .5f, ccc4f(1,1,1,.25f)));
    }

    bool init(Level const& level) {
        if (!CCNode::init()) return false;
        m_level = level;
        m_body = CCNode::create();
        this->addChild(m_body);
        auto shadow = roundRect(CW + 6, CH + 6, 14, ccc4f(0,0,0,.5f));
        shadow->setPosition({5, -6});
        m_body->addChild(shadow, -1);
        m_body->addChild(roundRect(CW, CH, 12, ccc4f(.055f,.062f,.085f,1)), 0);
        m_art = CCNode::create();
        m_body->addChild(m_art, 1);
        auto thumbBack = roundRect(146, 104, 7, ccc4f(.12f,.13f,.17f,1));
        thumbBack->setPosition({0, 24});
        m_art->addChild(thumbBack);
        m_frame = CCDrawNode::create();
        m_body->addChild(m_frame, 2);
        drawFrame({130,135,160});
        auto name = label(level.name, 15, CW - 18);
        name->setPosition({0, 100});
        m_body->addChild(name, 3);
        auto rank = label(fmt::format("AREDL #{}", level.position), 8, CW - 30, {190,195,210});
        rank->setPosition({0, 84});
        m_body->addChild(rank, 3);
        m_info = CCNode::create();
        m_body->addChild(m_info, 3);
        m_shade = CCLayerColor::create({0,0,0,0}, CW, CH);
        m_shade->setPosition({-CW/2, -CH/2});
        m_body->addChild(m_shade, 4);
        load();
        return true;
    }

public:
    static CardNode* create(Level const& level) {
        auto ret = new CardNode();
        if (ret->init(level)) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }

    void refresh(Level const& level) {
        m_level = level;
        m_info->removeAllChildren();
        if (!level.detailed) return;
        auto na = tr(Txt::NA);
        bool hasCreator = !level.creators.empty();
        auto who = hasCreator ? level.creators : level.publisher.empty() ? na : level.publisher;
        auto credit = label(fmt::format("{}: {}", tr(hasCreator ? Txt::Creator : Txt::Publisher), who), 10, CW - 16);
        credit->setPosition({0, -38});
        m_info->addChild(credit);
        float y = -58;
        auto row = [&](Txt key, std::string value) {
            auto l = label(fmt::format("{}: {}", tr(key), value.empty() ? na : value), 8, CW - 20, {180,186,204});
            l->setPosition({0, y});
            y -= 13;
            m_info->addChild(l);
        };
        row(Txt::Verifier, level.verifier);
        row(Txt::Attempts, overrideValue(level.levelID, "attempts"));
        row(Txt::Time, overrideValue(level.levelID, "time"));
        row(Txt::Date, level.date);
        load(); // retry with the video frame once the link is known
    }

    // depth 0 is the selected card
    void place(CCPoint center, int depth, bool animate) {
        CCPoint pos = center + ccp(depth * 24.f, depth * 5.f);
        float scale = 1.f - depth * .065f, rot = depth * 2.2f;
        this->stopAllActions();
        m_body->stopAllActions();
        if (animate) {
            this->runAction(CCEaseSineInOut::create(CCMoveTo::create(.35f, pos)));
            this->runAction(CCEaseSineInOut::create(CCScaleTo::create(.35f, scale)));
            this->runAction(CCEaseSineInOut::create(CCRotateTo::create(.35f, rot)));
            m_shade->stopAllActions();
            m_shade->runAction(CCFadeTo::create(.35f, depth * 45));
        } else {
            this->setPosition(pos);
            this->setScale(scale);
            this->setRotation(rot);
            m_shade->setOpacity(depth * 45);
        }
        m_body->setPosition({0, 0});
        if (depth == 0) {
            auto up = CCEaseSineInOut::create(CCMoveBy::create(1.6f, {0, 3}));
            auto down = CCEaseSineInOut::create(CCMoveBy::create(1.6f, {0, -3}));
            m_body->runAction(CCRepeatForever::create(CCSequence::create(up, down, nullptr)));
        }
    }

    void leave() {
        m_image.cancel();
        this->stopAllActions();
        this->runAction(CCSequence::create(
            CCEaseSineInOut::create(CCScaleTo::create(.25f, .01f)),
            CCRemoveSelf::create(), nullptr));
    }
};
