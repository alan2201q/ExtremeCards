#pragma once
#include "Data.hpp"
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>

constexpr float CW = 160.f, CH = 230.f;
constexpr float ANIM = .5f;

struct Art { Ref<CCTexture2D> texture, blur; ccColor3B accent; bool light; };
inline std::map<int, Art>& artCache() { static auto* c = new std::map<int, Art>(); return *c; }

// CCDrawNode defaults to premultiplied blending, which turned translucent fills solid
inline CCDrawNode* drawNode() {
    auto node = CCDrawNode::create();
    node->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
    return node;
}

inline CCDrawNode* roundRect(float w, float h, float r, ccColor4F fill, float border = 0.f, ccColor4F line = {0,0,0,0}) {
    std::vector<CCPoint> pts;
    float cx[4] = {w/2-r, -w/2+r, -w/2+r, w/2-r};
    float cy[4] = {h/2-r, h/2-r, -h/2+r, -h/2+r};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i <= 6; ++i) {
            float a = (c * 90.f + i * 15.f) * 3.14159265f / 180.f;
            pts.push_back({cx[c] + r * cosf(a), cy[c] + r * sinf(a)});
        }
    auto node = drawNode();
    node->drawPolygon(pts.data(), pts.size(), fill, border, line);
    return node;
}

inline ccColor4F rgba(ccColor3B c, float a) { return ccc4f(c.r/255.f, c.g/255.f, c.b/255.f, a); }

// Every level keeps the same GD font; overrides.json can force one
inline std::string fontFor(Level const& l) {
    auto custom = overrideValue(l, "font");
    if (!custom.empty()) return custom;
    constexpr int fonts[] = {3, 5, 8, 10, 11, 14, 15, 20, 23, 30};
    return fmt::format("gjFont{:02}.fnt", fonts[l.levelID % 10]);
}

// dark = black text with white outline, otherwise white text with black outline
inline CCNode* text(std::string const& s, std::string const& font, float height, float maxWidth, bool dark = false) {
    auto root = CCNode::create();
    auto make = [&](CCPoint offset, bool silhouette) {
        auto l = CCLabelBMFont::create(s.c_str(), font.c_str());
        if (!l) l = CCLabelBMFont::create(s.c_str(), "bigFont.fnt");
        auto size = l->getContentSize();
        float scale = height / std::max(size.height, 1.f);
        if (size.width * scale > maxWidth) scale = maxWidth / size.width;
        l->setScale(scale);
        l->setPosition(offset);
        if (silhouette) {
            if (auto shader = CCShaderCache::sharedShaderCache()->programForKey(kCCShader_PositionTextureA8Color)) {
                l->setShaderProgram(shader);
                l->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
            }
        }
        root->addChild(l);
        return l;
    };
    if (dark) {
        for (int i = 0; i < 8; ++i)
            make({.8f * cosf(i * .785398f), .8f * sinf(i * .785398f)}, true);
        make({0, 0}, false)->setColor({0, 0, 0});
    } else {
        make({0, 0}, false);
    }
    return root;
}

inline CCTexture2D* blurTexture(CCImage* image) {
    // 0 = sharp image, 100 = strongest blur
    int amount = static_cast<int>(Mod::get()->getSettingValue<int64_t>("blur"));
    const int W = static_cast<int>(256.f * std::pow(24.f / 256.f, amount / 100.f));
    const int H = W * 9 / 16;
    auto px = image->getData();
    int step = image->hasAlpha() ? 4 : 3;
    int iw = image->getWidth(), ih = image->getHeight();
    std::vector<uint8_t> smallBuffer(W * H * 4, 255), out(W * H * 4, 255);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            for (int c = 0; c < 3; ++c) {
                int sum = 0;
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i) {
                        int sx = (x * 4 + i) * iw / (W * 4), sy = (y * 4 + j) * ih / (H * 4);
                        sum += px[(sy * iw + sx) * step + c];
                    }
                smallBuffer[(y * W + x) * 4 + c] = sum / 16;
            }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            for (int c = 0; c < 3; ++c) {
                int sum = 0;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i)
                        sum += smallBuffer[(std::clamp(y + j, 0, H - 1) * W + std::clamp(x + i, 0, W - 1)) * 4 + c];
                out[(y * W + x) * 4 + c] = sum / 9;
            }
    auto tex = new CCTexture2D();
    tex->initWithData(out.data(), kCCTexture2DPixelFormat_RGBA8888, W, H, CCSizeMake(W, H));
    tex->setAntiAliasTexParameters();
    tex->autorelease();
    return tex;
}

class CardNode : public CCNode {
    CCNode *m_body = nullptr, *m_art = nullptr, *m_header = nullptr, *m_info = nullptr;
    CCDrawNode* m_frame = nullptr;
    CCNode* m_shade = nullptr;
    async::TaskHolder<web::WebResponse> m_image;
    Level m_level;
    ccColor3B m_accent {120, 128, 150};
    bool m_light = false, m_hasArt = false, m_busy = false;
    int m_stage = 0;

    std::string nextURL() {
        auto base = fmt::format("https://levelthumbs.prevter.me/thumbnail/{}", m_level.levelID);
        // Small (640x360) is enough for a card and downloads much faster
        if (m_stage == 0) { ++m_stage; return base + "/small"; }
        if (m_stage == 1) { ++m_stage; return base; }
        auto yt = youtubeID(m_level.video);
        if (m_stage == 2 && !yt.empty()) {
            ++m_stage;
            return fmt::format("https://img.youtube.com/vi/{}/hqdefault.jpg", yt);
        }
        return "";
    }

    std::filesystem::path thumbPath() {
        auto dir = Mod::get()->getSaveDir() / "thumbs";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return dir / fmt::format("{}.img", m_level.levelID);
    }

    void load() {
        if (m_hasArt || m_busy) return;
        auto it = artCache().find(m_level.levelID);
        if (it != artCache().end()) return showArt(it->second);
        // Thumbnails are kept on disk so later openings are instant
        if (m_stage == 0) {
            auto saved = utils::file::readBinary(thumbPath());
            if (saved.isOk() && decode(saved.unwrap())) return;
        }
        auto url = nextURL();
        if (url.empty()) return;
        m_busy = true;
        m_image.spawn(web::WebRequest().timeout(std::chrono::seconds(15)).get(url), [this](web::WebResponse res) {
            m_busy = false;
            if (res.ok() && decode(res.data())) {
                (void)utils::file::writeBinary(thumbPath(), res.data());
                return;
            }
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
            auto px = image->getData();
            int step = image->hasAlpha() ? 4 : 3;
            long total = static_cast<long>(image->getWidth()) * image->getHeight();
            long r = 0, g = 0, b = 0, n = 0;
            for (long i = 0; i < total; i += 97) {
                r += px[i*step]; g += px[i*step+1]; b += px[i*step+2]; ++n;
            }
            n = std::max(n, 1L);
            float ar = float(r) / n, ag = float(g) / n, ab = float(b) / n;
            float lum = .3f * ar + .59f * ag + .11f * ab;
            float boost = 190.f / std::max({ar, ag, ab, 1.f});
            // Soften saturation so the accent never overpowers the art
            float gray = lum * boost;
            auto ch = [&](float v) { return static_cast<GLubyte>(std::clamp(v * boost * .7f + gray * .3f, 0.f, 230.f)); };
            bool sharp = Mod::get()->getSettingValue<int64_t>("blur") == 0;
            Art art { texture, sharp ? texture : blurTexture(image), {ch(ar), ch(ag), ch(ab)}, lum > 125.f };
            if (artCache().size() > 30) artCache().clear();
            artCache()[m_level.levelID] = art;
            showArt(art);
        }
        texture->release();
        image->release();
        return ok;
    }

    void showArt(Art const& art) {
        m_hasArt = true;
        m_accent = art.accent;
        m_light = art.light;
        m_art->removeAllChildren();
        auto clip = CCClippingNode::create(roundRect(146, 104, 7, ccc4f(1,1,1,1)));
        auto spr = CCSprite::createWithTexture(art.texture);
        auto size = spr->getContentSize();
        spr->setScale(std::max(146 / size.width, 104 / size.height));
        clip->addChild(spr);
        clip->setPosition({0, 24});
        m_art->addChild(clip);
        style();
        drawInfo();
        if (onArt) onArt();
    }

    // Unique decoration per level
    void drawPattern() {
        auto node = drawNode();
        auto color = rgba(m_accent, .22f);
        int kind = m_level.levelID % 4;
        float gap = 14.f + m_level.levelID % 7;
        for (float x = -CW/2 + 10; x < CW/2 - 8; x += gap)
            for (float y = -CH/2 + 10; y < CH/2 - 8; y += gap) {
                if (kind == 0) node->drawSegment({x, y}, {x + 5, y + 5}, .7f, color);
                else if (kind == 1) node->drawDot({x, y}, 1.3f, color);
                else if (kind == 2) {
                    node->drawSegment({x - 3, y}, {x, y + 3}, .5f, color);
                    node->drawSegment({x, y + 3}, {x + 3, y}, .5f, color);
                } else {
                    node->drawSegment({x - 2, y}, {x + 2, y}, .5f, color);
                    node->drawSegment({x, y - 2}, {x, y + 2}, .5f, color);
                }
            }
        m_frame->addChild(node);
    }

    void style() {
        m_frame->removeAllChildren();
        drawPattern();
        m_frame->addChild(roundRect(CW, CH, 12, ccc4f(0,0,0,0), 1.6f, rgba(m_accent, 1)));
        m_frame->addChild(roundRect(CW - 8, CH - 8, 9, ccc4f(0,0,0,0), .4f, ccc4f(1,1,1,.3f)));
        m_header->removeAllChildren();
        auto plate = roundRect(146, 32, 7, plateColor());
        plate->setPosition({0, 94});
        m_header->addChild(plate);
        auto name = text(m_level.name, fontFor(m_level), 18, 138, m_light);
        name->setPosition({0, 100});
        m_header->addChild(name);
        auto rank = text(fmt::format("AREDL #{}", m_level.position), "bigFont.fnt", 8, 120, m_light);
        rank->setPosition({0, 85});
        m_header->addChild(rank);
    }

    ccColor4F plateColor() {
        return m_light ? ccc4f(.92f, .93f, .95f, .94f) : ccc4f(.02f, .025f, .04f, .82f);
    }

    void drawInfo() {
        m_info->removeAllChildren();
        if (!m_level.detailed) {
            auto wait = text(tr(Txt::Loading), "bigFont.fnt", 10, 120);
            wait->setPosition({0, -60});
            m_info->addChild(wait);
            return;
        }
        auto plate = roundRect(146, 74, 8, plateColor(), .6f, rgba(m_accent, .9f));
        plate->setPosition({0, -71});
        m_info->addChild(plate);
        float y = -46;
        auto row = [&](Txt key, std::string const& value, float height) {
            auto l = text(fmt::format("{}: {}", tr(key), value), "bigFont.fnt", height, 136, m_light);
            l->setPosition({0, y});
            y -= 17;
            m_info->addChild(l);
        };
        row(Txt::Creator, creditName(m_level), 11);
        row(Txt::Verifier, m_level.verifier.empty() ? tr(Txt::NA) : m_level.verifier, 10);
        auto attempts = overrideValue(m_level, "attempts");
        if (!attempts.empty()) row(Txt::Attempts, attempts, 10);
        row(Txt::Date, m_level.date.empty() ? tr(Txt::NA) : m_level.date, 10);
    }

    bool init(Level const& level) {
        if (!CCNode::init()) return false;
        m_level = level;
        m_body = CCNode::create();
        this->addChild(m_body);
        auto shadow = roundRect(CW + 6, CH + 6, 14, ccc4f(0,0,0,.45f));
        shadow->setPosition({4, -5});
        m_body->addChild(shadow, -1);
        m_body->addChild(roundRect(CW, CH, 12, ccc4f(.05f,.06f,.09f,1)), 0);
        m_frame = drawNode();
        m_body->addChild(m_frame, 1);
        m_art = CCNode::create();
        m_body->addChild(m_art, 2);
        m_header = CCNode::create();
        m_body->addChild(m_header, 3);
        m_info = CCNode::create();
        m_body->addChild(m_info, 3);
        m_shade = CCNode::create();
        m_body->addChild(m_shade, 4);
        style();
        load();
        return true;
    }

public:
    std::function<void()> onArt;

    static CardNode* create(Level const& level) {
        auto ret = new CardNode();
        if (ret->init(level)) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }

    void refresh(Level const& level) {
        m_level = level;
        drawInfo();
        load();
    }

    // depth 0 is the selected card
    void place(CCPoint center, int depth, bool animate) {
        CCPoint pos = center + ccp(depth * 24.f, depth * 5.f);
        float scale = 1.f - depth * .065f, rot = depth * 2.2f;
        this->stopAllActions();
        m_body->stopAllActions();
        if (animate) {
            this->runAction(CCEaseSineInOut::create(CCMoveTo::create(ANIM, pos)));
            this->runAction(CCEaseSineInOut::create(CCScaleTo::create(ANIM, scale)));
            this->runAction(CCEaseSineInOut::create(CCRotateTo::create(ANIM, rot)));
        } else {
            this->setPosition(pos);
            this->setScale(scale);
            this->setRotation(rot);
        }
        m_shade->removeAllChildren();
        if (depth) m_shade->addChild(roundRect(CW, CH, 12, ccc4f(0, 0, 0, depth * .17f)));
        if (depth == 0) {
            auto up = CCEaseSineInOut::create(CCMoveTo::create(1.6f, {0, 3}));
            auto down = CCEaseSineInOut::create(CCMoveTo::create(1.6f, {0, 0}));
            m_body->runAction(CCRepeatForever::create(CCSequence::create(up, down, nullptr)));
        }
    }

    void leave() {
        m_image.cancel();
        onArt = nullptr;
        this->stopAllActions();
        this->runAction(CCEaseSineInOut::create(CCMoveBy::create(.4f, {-70, -10})));
        this->runAction(CCSequence::create(
            CCEaseSineInOut::create(CCScaleTo::create(.4f, .01f)),
            CCRemoveSelf::create(), nullptr));
    }
};
