#pragma once
#include <Geode/Geode.hpp>
#include <array>
#include <map>
using namespace geode::prelude;

enum class Txt { Search, Loading, Error, NoResults, Creator, Publisher, Verifier, Attempts, Time, Date, Video, Showcase, NA, Retry };

inline std::string tr(Txt t) {
    static std::array<std::array<char const*, 3>, 14> const table {{
        {"Search by name", "Buscar por nombre", "Поиск по названию"},
        {"Loading...", "Cargando...", "Загрузка..."},
        {"Could not load AREDL", "No se pudo cargar AREDL", "Не удалось загрузить AREDL"},
        {"No results", "Sin resultados", "Ничего не найдено"},
        {"Creator", "Creador", "Автор"},
        {"Publisher", "Publicador", "Опубликовал"},
        {"Verifier", "Verificador", "Верификатор"},
        {"Attempts", "Intentos", "Попытки"},
        {"Time", "Tiempo", "Время"},
        {"Date", "Fecha", "Дата"},
        {"Verification", "Verificación", "Верификация"},
        {"Showcase", "Showcase", "Шоукейс"},
        {"Not available", "No disponible", "Нет данных"},
        {"Retry", "Reintentar", "Повторить"}
    }};
    auto lang = Mod::get()->getSettingValue<std::string>("language");
    int i = lang == "Español" ? 1 : lang == "Русский" ? 2 : 0;
    return table[static_cast<int>(t)][i];
}

struct Level {
    std::string uuid, name;
    int position = 0, levelID = 0;
    // Filled lazily from /levels/{uuid} and /creators
    bool detailed = false, creditsLoaded = false;
    std::string creators, publisher, verifier, date, video;
};

inline std::string str(matjson::Value const& v, char const* key) {
    return v.contains(key) ? v[key].asString().unwrapOr("") : "";
}
inline std::string userName(matjson::Value const& v) {
    auto n = str(v, "global_name");
    return n.empty() ? str(v, "username") : n;
}

inline std::vector<Level> parseList(matjson::Value const& json) {
    std::vector<Level> out;
    if (!json.isArray()) return out;
    for (auto const& v : json) {
        Level l;
        l.uuid = str(v, "id");
        l.name = str(v, "name");
        l.position = v["position"].asInt().unwrapOr(0);
        l.levelID = v["level_id"].asInt().unwrapOr(0);
        if (!l.uuid.empty() && l.position > 0) out.push_back(std::move(l));
    }
    std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return a.position < b.position; });
    return out;
}

inline void parseDetail(Level& l, matjson::Value const& v) {
    if (v.contains("publisher")) l.publisher = userName(v["publisher"]);
    if (v.contains("verifications") && v["verifications"].isArray()) {
        for (auto const& r : v["verifications"]) {
            l.video = str(r, "video_url");
            if (r.contains("submitted_by")) l.verifier = userName(r["submitted_by"]);
            auto when = str(r, "achieved_at");
            if (when.size() >= 10) l.date = when.substr(0, 10);
            break;
        }
    }
    l.detailed = true;
}

inline void parseCreators(Level& l, matjson::Value const& v) {
    if (!v.isArray()) return;
    std::string names;
    int count = 0;
    for (auto const& u : v) {
        auto n = userName(u);
        if (n.empty()) continue;
        if (count < 2) names += (count ? ", " : "") + n;
        ++count;
    }
    if (count > 2) names += fmt::format(" +{}", count - 2);
    l.creators = names;
    l.creditsLoaded = true;
}

// Manual data that AREDL does not provide: showcase, attempts, time
inline std::string overrideValue(int levelID, char const* key) {
    static auto* data = new matjson::Value(
        utils::file::readJson(Mod::get()->getResourcesDir() / "overrides.json").unwrapOr(matjson::Value::object())
    );
    auto id = std::to_string(levelID);
    return data->contains(id) ? str((*data)[id], key) : "";
}

inline std::string youtubeID(std::string const& url) {
    for (std::string mark : {"youtu.be/", "v=", "/shorts/", "/live/"}) {
        auto p = url.find(mark);
        if (p != std::string::npos && url.find("youtu") != std::string::npos) {
            auto id = url.substr(p + mark.size(), 11);
            if (id.size() == 11) return id;
        }
    }
    return "";
}
