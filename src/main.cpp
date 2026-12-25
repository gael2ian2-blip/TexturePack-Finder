#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/file.hpp>
#include <matjson.hpp>

using namespace geode::prelude;

struct RemotePack {
    std::string id;
    std::string name;
    std::string author;
    std::string downloadUrl;
    std::vector<std::string> sheets;
};

static std::vector<RemotePack> g_cachedPacks;
static bool g_packsLoaded = false;

bool isSpanish() {
    return Mod::get()->getSettingValue<std::string>("language") == "Espanol";
}

std::string tr(std::string_view en, std::string_view es) {
    return isSpanish() ? std::string(es) : std::string(en);
}

std::string resolveFrameName(CCSprite* sprite) {
    if (!sprite) return "";
    if (auto* frame = sprite->displayFrame()) {
        auto* dict = CCSpriteFrameCache::sharedSpriteFrameCache()->m_pSpriteFrames;
        CCDictElement* el = nullptr;
        CCDICT_FOREACH(dict, el) {
            if (el->getObject() == frame) {
                return el->getStrKey();
            }
        }
    }
    if (auto* tex = sprite->getTexture()) {
        auto* texDict = CCTextureCache::sharedTextureCache()->m_pTextures;
        CCDictElement* el = nullptr;
        CCDICT_FOREACH(texDict, el) {
            if (el->getObject() == tex) {
                std::string path = el->getStrKey();
                auto pos = path.find_last_of("/\\");
                return (pos != std::string::npos) ? path.substr(pos + 1) : path;
            }
        }
    }
    return "";
}

CCSprite* findTopSpriteAt(CCNode* node, CCPoint worldPos, CCNode* ignoreRoot) {
    if (!node || !node->isVisible() || node == ignoreRoot) return nullptr;

    auto* children = node->getChildren();
    if (children) {
        for (int i = static_cast<int>(children->count()) - 1; i >= 0; --i) {
            auto* child = static_cast<CCNode*>(children->objectAtIndex(i));
            if (auto* hit = findTopSpriteAt(child, worldPos, ignoreRoot)) {
                return hit;
            }
        }
    }

    if (auto* sprite = typeinfo_cast<CCSprite*>(node)) {
        CCPoint local = sprite->convertToNodeSpace(worldPos);
        CCSize size = sprite->getContentSize();
        if (local.x >= 0 && local.y >= 0 && local.x <= size.width && local.y <= size.height) {
            if (!resolveFrameName(sprite).empty()) {
                return sprite;
            }
        }
    }
    return nullptr;
}

bool matchesSprite(const RemotePack& pack, const std::string& spriteName) {
    std::string lowerSprite = utils::string::toLower(spriteName);
    for (const auto& sheet : pack.sheets) {
        std::string lowerSheet = utils::string::toLower(sheet);
        if (lowerSprite.find(lowerSheet) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::filesystem::path getPacksDir() {
    return dirs::getGeodeDir() / "config" / "geode.texture-loader" / "packs";
}

bool isPackInstalled(const std::string& packId) {
    auto zipPath = getPacksDir() / (packId + ".zip");
    return std::filesystem::exists(zipPath);
}

class AvailablePacksPopup : public geode::Popup {
protected:
    std::string m_spriteName;
    std::vector<RemotePack> m_matching;
    CCNode* m_listContainer = nullptr;
    EventListener<web::WebTask> m_downloadListener;

    bool init(std::string const& spriteName) {
        if (!Popup::init(360.f, 240.f)) return false;

        m_spriteName = spriteName;
        this->setTitle(tr("Available Texture Packs", "Texture Packs Disponibles"));

        auto* sub = CCLabelBMFont::create(
            fmt::format("{}: {}", tr("Sprite", "Textura"), m_spriteName).c_str(),
            "goldFont.fnt"
        );
        sub->setScale(0.45f);
        sub->setPosition({m_size.width / 2.f, m_size.height - 42.f});
        m_mainLayer->addChild(sub);

        m_listContainer = CCNode::create();
        m_listContainer->setContentSize({320.f, 165.f});
        m_listContainer->setPosition({20.f, 15.f});
        m_mainLayer->addChild(m_listContainer);

        this->filterAndBuild();
        return true;
    }

    void filterAndBuild() {
        m_matching.clear();
        for (const auto& p : g_cachedPacks) {
            if (matchesSprite(p, m_spriteName)) {
                m_matching.push_back(p);
            }
        }
        this->rebuildList();
    }

    void rebuildList() {
        m_listContainer->removeAllChildren();

        if (m_matching.empty()) {
            auto* emptyLbl = CCLabelBMFont::create(
                tr("No Texture Packs found for this sprite.", "No hay Texture Packs para esta textura.").c_str(),
                "bigFont.fnt"
            );
            emptyLbl->setScale(0.42f);
            emptyLbl->setPosition({160.f, 85.f});
            m_listContainer->addChild(emptyLbl);
            return;
        }

        float startY = 142.f;
        for (size_t i = 0; i < m_matching.size() && i < 4; ++i) {
            const auto& pack = m_matching[i];
            float y = startY - static_cast<float>(i) * 38.f;

            auto* rowBg = CCScale9Sprite::create("square02b_001.png");
            rowBg->setColor({0, 0, 0});
            rowBg->setOpacity(90);
            rowBg->setContentSize({310.f, 32.f});
            rowBg->setPosition({160.f, y});
            m_listContainer->addChild(rowBg);

            auto* nameLbl = CCLabelBMFont::create(pack.name.c_str(), "bigFont.fnt");
            nameLbl->setScale(0.42f);
            nameLbl->setAnchorPoint({0.f, 0.5f});
            nameLbl->setPosition({16.f, y + 4.f});
            m_listContainer->addChild(nameLbl);

            auto* authLbl = CCLabelBMFont::create(
                fmt::format("by {}", pack.author).c_str(),
                "goldFont.fnt"
            );
            authLbl->setScale(0.32f);
            authLbl->setAnchorPoint({0.f, 0.5f});
            authLbl->setPosition({16.f, y - 8.f});
            m_listContainer->addChild(authLbl);

            bool active = isPackInstalled(pack.id);
            auto* checkSpr = CCSprite::createWithSpriteFrameName(
                active ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png"
            );
            checkSpr->setScale(0.75f);

            auto* menu = CCMenu::create();
            menu->setPosition({295.f, y});
            auto* btn = CCMenuItemSpriteExtra::create(
                checkSpr, this, menu_selector(AvailablePacksPopup::onTogglePack)
            );
            btn->setTag(static_cast<int>(i));
            menu->addChild(btn);
            m_listContainer->addChild(menu);
        }
    }
    void onTogglePack(CCObject* sender) {
        int idx = sender->getTag();
        if (idx < 0 || idx >= static_cast<int>(m_matching.size())) return;
        RemotePack pack = m_matching[idx];

        auto destZip = getPacksDir() / (pack.id + ".zip");

        if (std::filesystem::exists(destZip)) {
            std::error_code ec;
            std::filesystem::remove(destZip, ec);
            Notification::create(
                fmt::format("{}: {}", tr("Removed", "Desactivado"), pack.name),
                NotificationIcon::Info
            )->show();
            this->rebuildList();
            return;
        }

        if (pack.downloadUrl.find("http") != 0) {
            FLAlertLayer::create(
                "TexturePack Finder",
                tr("Download URL not configured yet in packs.json.", "El link de descarga aun no esta puesto en packs.json."),
                "OK"
            )->show();
            return;
        }

        Notification::create(
            fmt::format("{} {}...", tr("Downloading", "Descargando"), pack.name),
            NotificationIcon::Loading
        )->show();

        m_downloadListener.bind([this, pack, destZip](web::WebTask::Event* e) {
            if (auto* res = e->getValue()) {
                if (res->ok()) {
                    std::error_code ec;
                    std::filesystem::create_directories(getPacksDir(), ec);
                    auto bytes = res->data();
                    if (file::writeBinary(destZip, bytes).isOk()) {
                        Notification::create(
                            fmt::format("{} {}!", tr("Installed", "Instalado"), pack.name),
                            NotificationIcon::Success
                        )->show();
                        this->rebuildList();
                    }
                } else {
                    Notification::create(
                        tr("Download failed!", "Error al descargar!"),
                        NotificationIcon::Error
                    )->show();
                }
            }
        });

        auto req = web::WebRequest();
        m_downloadListener.setFilter(req.get(pack.downloadUrl));
    }

public:
    static AvailablePacksPopup* create(std::string const& spriteName) {
        auto* ret = new AvailablePacksPopup();
        if (ret && ret->init(spriteName)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class CrosshairOverlay : public CCLayer {
protected:
    CCSprite* m_crosshair = nullptr;
    CCScale9Sprite* m_sidePanel = nullptr;
    CCLabelBMFont* m_spriteLabel = nullptr;
    CCNode* m_previewHolder = nullptr;
    std::string m_selectedSprite;
    bool m_dragging = false;

    bool init() override {
        if (!CCLayer::init()) return false;

        this->setTouchEnabled(true);
        this->setTouchMode(kCCTouchesOneByOne);
        this->setTouchPriority(-500);

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        m_crosshair = CCSprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
        m_crosshair->setColor({255, 230, 0});
        m_crosshair->setScale(0.85f);
        m_crosshair->setPosition({36.f, 45.f});
        this->addChild(m_crosshair, 10);

        m_sidePanel = CCScale9Sprite::create("GJ_square01.png");
        m_sidePanel->setContentSize({150.f, 185.f});
        m_sidePanel->setPosition({winSize.width - 82.f, winSize.height / 2.f});
        this->addChild(m_sidePanel, 5);

        auto* title = CCLabelBMFont::create("Tex Finder", "goldFont.fnt");
        title->setScale(0.55f);
        title->setPosition({75.f, 168.f});
        m_sidePanel->addChild(title);

        auto* hint = CCLabelBMFont::create(
            tr("Drag crosshair to sprite", "Arrastra la mira a una textura").c_str(),
            "chatFont.fnt"
        );
        hint->setScale(0.55f);
        hint->setPosition({75.f, 148.f});
        m_sidePanel->addChild(hint);

        m_previewHolder = CCNode::create();
        m_previewHolder->setPosition({75.f, 102.f});
        m_sidePanel->addChild(m_previewHolder);

        m_spriteLabel = CCLabelBMFont::create("None", "bigFont.fnt");
        m_spriteLabel->setScale(0.32f);
        m_spriteLabel->setPosition({75.f, 58.f});
        m_sidePanel->addChild(m_spriteLabel);

        auto* menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_sidePanel->addChild(menu);

        auto* searchSpr = ButtonSprite::create(
            tr("Find Packs", "Buscar Packs").c_str(),
            "goldFont.fnt", "GJ_button_01.png", 0.75f
        );
        searchSpr->setScale(0.65f);
        auto* searchBtn = CCMenuItemSpriteExtra::create(
            searchSpr, this, menu_selector(CrosshairOverlay::onOpenPacks)
        );
        searchBtn->setPosition({75.f, 26.f});
        menu->addChild(searchBtn);

        auto* closeSpr = CCSprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
        closeSpr->setScale(0.65f);
        auto* closeBtn = CCMenuItemSpriteExtra::create(
            closeSpr, this, menu_selector(CrosshairOverlay::onCloseOverlay)
        );
        closeBtn->setPosition({145.f, 180.f});
        menu->addChild(closeBtn);

        return true;
    }

    void inspectAt(CCPoint pos) {
        auto* scene = CCDirector::sharedDirector()->getRunningScene();
        auto* hit = findTopSpriteAt(scene, pos, this);
        if (!hit) return;

        std::string name = resolveFrameName(hit);
        if (name.empty() || name == m_selectedSprite) return;

        m_selectedSprite = name;
        m_spriteLabel->setString(name.c_str());
        if (m_spriteLabel->getContentSize().width * 0.32f > 135.f) {
            m_spriteLabel->setScale(135.f / m_spriteLabel->getContentSize().width);
        }

        m_previewHolder->removeAllChildren();
        CCSprite* preview = nullptr;
        if (CCSpriteFrameCache::sharedSpriteFrameCache()->spriteFrameByName(name.c_str())) {
            preview = CCSprite::createWithSpriteFrameName(name.c_str());
        } else {
            preview = CCSprite::create(name.c_str());
        }

        if (preview) {
            float maxDim = std::max(preview->getContentSize().width, preview->getContentSize().height);
            if (maxDim > 0.f) {
                preview->setScale(std::min(1.0f, 52.f / maxDim));
            }
            m_previewHolder->addChild(preview);
        }
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        CCPoint pos = touch->getLocation();
        if (m_crosshair->boundingBox().containsPoint(pos)) {
            m_dragging = true;
            return true;
        }
        return false;
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        if (!m_dragging) return;
        CCPoint pos = touch->getLocation();
        m_crosshair->setPosition(pos);
        this->inspectAt(pos);
    }

    void ccTouchEnded(CCTouch* touch, CCEvent*) override {
        if (m_dragging) {
            this->inspectAt(touch->getLocation());
            m_dragging = false;
        }
    }

    void onOpenPacks(CCObject*) {
        if (m_selectedSprite.empty()) {
            Notification::create(
                tr("Point the crosshair at a sprite first!", "Apunta la mira a una textura primero!"),
                NotificationIcon::Warning
            )->show();
            return;
        }
        AvailablePacksPopup::create(m_selectedSprite)->show();
    }

    void onCloseOverlay(CCObject*) {
        this->removeFromParent();
    }

public:
    static CrosshairOverlay* create() {
        auto* ret = new CrosshairOverlay();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class $modify(TexFinderMenuLayer, MenuLayer) {
    struct Fields {
        EventListener<web::WebTask> m_jsonListener;
    };

    bool init() override {
        if (!MenuLayer::init()) return false;

        this->fetchPacksDatabase();

        auto* spr = CCSprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
        spr->setColor({0, 220, 255});
        auto* btn = CCMenuItemSpriteExtra::create(
            spr, this, menu_selector(TexFinderMenuLayer::onOpenTexFinder)
        );
        btn->setID("tex-finder-btn"_spr);

        if (auto* menu = this->getChildByID("bottom-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        }
        return true;
    }

    void fetchPacksDatabase() {
        if (g_packsLoaded) return;

        m_fields->m_jsonListener.bind([](web::WebTask::Event* e) {
            if (auto* res = e->getValue()) {
                if (res->ok()) {
                    auto parsed = res->json();
                    if (parsed.isOk()) {
                        auto root = parsed.unwrap();
                        if (root.contains("packs") && root["packs"].isArray()) {
                            g_cachedPacks.clear();
                            for (const auto& item : root["packs"].asArray().unwrap()) {
                                RemotePack p;
                                p.id = item["id"].asString().unwrapOr("");
                                p.name = item["name"].asString().unwrapOr("Unknown");
                                p.author = item["author"].asString().unwrapOr("Unknown");
                                p.downloadUrl = item["download_url"].asString().unwrapOr("");
                                if (item.contains("sheets") && item["sheets"].isArray()) {
                                    for (const auto& s : item["sheets"].asArray().unwrap()) {
                                        p.sheets.push_back(s.asString().unwrapOr(""));
                                    }
                                }
                                                              if (!p.id.empty()) {
                                    g_cachedPacks.push_back(p);
                                }
                            }
                            g_packsLoaded = true;
                        }
                    }
                }
            }
        });
        auto req = web::WebRequest();
        std::string jsonUrl = "https://raw.github";
        jsonUrl += "usercontent.com/";
        jsonUrl += "gael2ian2-blip/TexturePack-Finder/main/packs.json";
        m_fields->m_jsonListener.setFilter(req.get(jsonUrl));
    }
    void onOpenTexFinder(CCObject*) {
        auto* scene = CCDirector::sharedDirector()->getRunningScene();
        if (!scene->getChildByID("tex-finder-overlay"_spr)) {
            auto* overlay = CrosshairOverlay::create();
            overlay->setID("tex-finder-overlay"_spr);
            scene->addChild(overlay, 1000);
        }
    }
};
};
