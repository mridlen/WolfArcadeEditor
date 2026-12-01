#include "GameData.h"

#include "Tools.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QRegularExpression>

#include <algorithm>
#include <cstring>

namespace {

// Tokenizer for the ZDoom-style definition files (DECORATE, xlat, name maps).
struct DefTok {
    QString text;
    bool isString = false;
};

QVector<DefTok> tokenize(const QByteArray &data)
{
    QVector<DefTok> out;
    const char *s = data.constData();
    const int n = data.size();
    int i = 0;
    while (i < n) {
        char c = s[i];
        if (c == '/' && i + 1 < n && s[i + 1] == '/') {
            while (i < n && s[i] != '\n') ++i;
        } else if (c == '/' && i + 1 < n && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(s[i] == '*' && s[i + 1] == '/')) ++i;
            i += 2;
        } else if (c == '"') {
            int b = ++i;
            while (i < n && s[i] != '"') {
                if (s[i] == '\\') ++i;
                ++i;
            }
            out.push_back({QString::fromLatin1(s + b, std::min(i, n) - b), true});
            ++i;
        } else if (std::isspace((unsigned char)c)) {
            ++i;
        } else if (std::strchr("{}:;,=()[]|", c)) {
            out.push_back({QString(QChar(c)), false});
            ++i;
        } else {
            int b = i;
            while (i < n && !std::isspace((unsigned char)s[i]) && !std::strchr("{}:;,=()[]|\"", s[i])) ++i;
            out.push_back({QString::fromLatin1(s + b, i - b), false});
        }
    }
    return out;
}

// "Gray Stone 1 N/S" -> "Gray Stone 1"
QString stripFaceSuffix(QString s)
{
    static const QRegularExpression re(QStringLiteral("\\s*(N/S|E/W)\\s*$"), QRegularExpression::CaseInsensitiveOption);
    return s.remove(re).trimmed();
}

QColor categoryColor(const QString &cat)
{
    static const QHash<QString, QColor> colors = {
        {"Player Starts", QColor(80, 220, 80)}, {"Enemies", QColor(230, 60, 60)},
        {"Bosses", QColor(200, 40, 160)},       {"Ghosts", QColor(140, 120, 255)},
        {"Ammo", QColor(230, 200, 60)},         {"Health", QColor(60, 200, 230)},
        {"Keys", QColor(255, 220, 0)},          {"Treasure", QColor(255, 170, 40)},
        {"Weapons", QColor(240, 140, 60)},      {"Decorations", QColor(150, 150, 150)},
        {"Markers", QColor(255, 255, 255)},     {"Items", QColor(255, 120, 200)},
    };
    return colors.value(cat, QColor(200, 200, 200));
}

quint16 rd16(const uchar *p) { return quint16(p[0] | (p[1] << 8)); }
quint32 rd32(const uchar *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (quint32(p[3]) << 24); }

} // namespace

GameData::Variant GameData::variantFor(const QString &ext)
{
    const QString e = ext.toUpper();
    if (e == "SOD" || e == "SD1" || e == "SD2" || e == "SD3")
        return {e, "sodmap.txt", "xlat/spear.txt", "spearpal.lmp"};
    if (e == "SDM") return {e, "sdmmap.txt", "xlat/spear.txt", "spearpal.lmp"};
    if (e == "WL1") return {e, "wl1map.txt", "xlat/wolf3d.txt", "wolfpal.lmp"};
    return {e.isEmpty() ? QString("WL6") : e, "wl6map.txt", "xlat/wolf3d.txt", "wolfpal.lmp"};
}

QByteArray GameData::readDef(const QString &rel) const
{
    if (!m_defsDir.isEmpty()) {
        QFile f(QDir(m_defsDir).filePath(rel));
        if (f.open(QIODevice::ReadOnly)) return f.readAll();
    }
    QFile f(QStringLiteral(":/game/") + rel);
    if (f.open(QIODevice::ReadOnly)) return f.readAll();
    return {};
}

void GameData::load(const QString &definitionsDir, const QString &vswapPath)
{
    *this = GameData();
    m_defsDir = definitionsDir;
    if (!m_defsDir.isEmpty() && !QFileInfo::exists(QDir(m_defsDir).filePath("wl6map.txt"))) {
        m_warnings << QStringLiteral("Definitions folder %1 has no wl6map.txt; using the bundled definitions.")
                          .arg(m_defsDir);
        m_defsDir.clear();
    }
    m_variant = variantFor(QFileInfo(vswapPath).suffix());

    QByteArray pal = readDef(m_variant.palette);
    m_palette.resize(256);
    for (int i = 0; i < 256; ++i)
        m_palette[i] = pal.size() >= 768 ? qRgb(uchar(pal[i * 3]), uchar(pal[i * 3 + 1]), uchar(pal[i * 3 + 2]))
                                         : qRgb(i, i, i);

    loadNameMap(readDef(m_variant.nameMap));
    if (!vswapPath.isEmpty()) loadVswap(vswapPath);

    // Wall list for browsers: every named wall present in the VSWAP (or all
    // names when no VSWAP is loaded).
    for (const QString &n : m_textureNames) {
        if (m_hasImages && !m_walls.contains(n.toUpper())) continue;
        m_wallList.push_back({n, m_textureComments.value(n.toUpper())});
    }

    struct DecFile { const char *file; const char *cat; };
    static const DecFile files[] = {
        {"actors/wolf/wolfguards.txt", "Enemies"},    {"actors/wolf/wolfbosses.txt", "Bosses"},
        {"actors/wolf/hitler.txt", "Bosses"},         {"actors/wolf/spearbosses.txt", "Bosses"},
        {"actors/wolf/angelofdeath.txt", "Bosses"},   {"actors/wolf/wolfghosts.txt", "Ghosts"},
        {"actors/wolf/wolfammo.txt", "Ammo"},         {"actors/wolf/wolfhealth.txt", "Health"},
        {"actors/wolf/wolfkeys.txt", "Keys"},         {"actors/wolf/wolfbonus.txt", "Treasure"},
        {"actors/wolf/wolfweapons.txt", "Weapons"},   {"actors/wolf/spearofdestiny.txt", "Items"},
        {"actors/wolf/decorations.txt", "Decorations"}, {"actors/patrolpoint.txt", "Markers"},
        {"actors/wolf/rocket.txt", "Projectiles"},    {"actors/wolf/wolfplayer.txt", "Player"},
        {"actors/wolf/macintosh.txt", "Macintosh"},
    };
    for (int i = 1; i <= 11; ++i) {
        ActorDef a;
        a.name = i <= 11 ? QStringLiteral("$Player%1Start").arg(i) : QString();
        a.category = "Player Starts";
        a.special = true;
        a.hasAngles = true;
        m_actors.push_back(a);
    }
    {
        ActorDef a;
        a.name = "$DeathmatchStart";
        a.category = "Player Starts";
        a.special = true;
        a.hasAngles = true;
        m_actors.push_back(a);
    }
    for (const DecFile &f : files) loadDecorate(f.file, f.cat);
    resolveActors();

    loadXlatTiles(m_variant.xlat);

    m_status = QStringLiteral("%1: %2 walls, %3 sprites, %4 actors%5")
                   .arg(m_variant.extension)
                   .arg(m_walls.size())
                   .arg(m_sprites.size())
                   .arg(m_actors.size())
                   .arg(m_defsDir.isEmpty() ? QStringLiteral(" (bundled definitions)") : QString());
}

void GameData::loadNameMap(const QByteArray &text)
{
    const QVector<DefTok> t = tokenize(text);
    for (int i = 0; i + 1 < t.size(); ++i) {
        if (t[i].isString || t[i + 1].text != "{") continue;
        QString section = t[i].text.toLower();
        QStringList *target = section == "textures" ? &m_textureNames : section == "sprites" ? &m_spriteNames : nullptr;
        int j = i + 2;
        for (; j < t.size() && t[j].text != "}"; ++j) {
            if (target && t[j].isString) target->push_back(t[j].text);
        }
        i = j;
    }
    // Comments after texture names give friendly names; scan raw lines.
    static const QRegularExpression line(QStringLiteral("\"([A-Za-z0-9_]+)\"\\s*,?\\s*//\\s*(.*)$"));
    bool inTextures = false;
    for (const QByteArray &raw : text.split('\n')) {
        QString l = QString::fromLatin1(raw).trimmed();
        if (l.startsWith("textures")) inTextures = true;
        else if (inTextures && l.startsWith('}')) inTextures = false;
        if (!inTextures) continue;
        auto m = line.match(l);
        if (m.hasMatch()) m_textureComments.insert(m.captured(1).toUpper(), m.captured(2).trimmed());
    }
}

void GameData::loadVswap(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        m_warnings << QStringLiteral("Can't open %1").arg(path);
        return;
    }
    const QByteArray data = f.readAll();
    const uchar *d = reinterpret_cast<const uchar *>(data.constData());
    const qint64 size = data.size();
    if (size < 6) {
        m_warnings << QStringLiteral("%1 is too small to be a VSWAP file").arg(path);
        return;
    }
    const int chunks = rd16(d), firstSprite = rd16(d + 2), firstSound = rd16(d + 4);
    if (6 + qint64(chunks) * 6 > size || firstSprite > firstSound || firstSound > chunks) {
        m_warnings << QStringLiteral("%1 has a bad VSWAP header").arg(path);
        return;
    }
    auto chunkOfs = [&](int i) { return qint64(rd32(d + 6 + i * 4)); };
    auto chunkLen = [&](int i) { return qint64(rd16(d + 6 + chunks * 4 + i * 2)); };

    for (int i = 0; i < firstSprite; ++i) {
        qint64 ofs = chunkOfs(i);
        if (ofs == 0 || ofs + 4096 > size) continue;
        QImage img(64, 64, QImage::Format_RGB32);
        const uchar *src = d + ofs;
        for (int x = 0; x < 64; ++x)
            for (int y = 0; y < 64; ++y) img.setPixel(x, y, m_palette[src[x * 64 + y]]);
        QString name = i < m_textureNames.size() ? m_textureNames[i] : QStringLiteral("WALL%1").arg(i, 4, 10, QChar('0'));
        if (i >= m_textureNames.size()) m_textureNames.push_back(name);
        m_walls.insert(name.toUpper(), img);
    }
    for (int i = firstSprite; i < firstSound; ++i) {
        qint64 ofs = chunkOfs(i), len = chunkLen(i);
        if (ofs == 0 || len < 4 || ofs + len > size) continue;
        const uchar *s = d + ofs;
        int left = rd16(s), right = rd16(s + 2);
        if (left > 63 || right > 63 || left > right || 4 + (right - left + 1) * 2 > len) continue;
        QImage img(64, 64, QImage::Format_ARGB32);
        img.fill(Qt::transparent);
        for (int x = left; x <= right; ++x) {
            int cmd = rd16(s + 4 + (x - left) * 2);
            while (cmd + 6 <= len) {
                int endY = rd16(s + cmd) / 2;
                if (endY == 0) break;
                int top = qint16(rd16(s + cmd + 2));
                int startY = rd16(s + cmd + 4) / 2;
                for (int y = startY; y < endY && y < 64; ++y) {
                    int idx = top + y;
                    if (idx >= 0 && idx < len) img.setPixel(x, y, m_palette[s[idx]]);
                }
                cmd += 6;
            }
        }
        int local = i - firstSprite;
        QString name = local < m_spriteNames.size() ? m_spriteNames[local] : QStringLiteral("SPR%1").arg(local);
        m_sprites.insert(name.toUpper(), img);
    }
    m_vswapPath = path;
    m_hasImages = !m_walls.isEmpty();
}

void GameData::loadDecorate(const QString &rel, const QString &category, int depth)
{
    if (depth > 8) return;
    const QVector<DefTok> t = tokenize(readDef(rel));
    for (int i = 0; i < t.size(); ++i) {
        if (t[i].isString || t[i].text.compare("actor", Qt::CaseInsensitive) != 0 || i + 1 >= t.size()) continue;
        ActorDef a;
        a.category = category;
        a.name = t[++i].text;
        ++i;
        // Header up to '{'
        for (; i < t.size() && t[i].text != "{"; ++i) {
            if (t[i].text == ":" && i + 1 < t.size()) a.parent = t[++i].text;
            else if (t[i].text.compare("replaces", Qt::CaseInsensitive) == 0) ++i;
            else {
                bool ok = false;
                int n = t[i].text.toInt(&ok);
                if (ok) a.ednum = n;
            }
        }
        // Body
        int depthB = 0;
        bool inStates = false, afterSpawn = false;
        for (; i < t.size(); ++i) {
            const QString &w = t[i].text;
            if (w == "{") { ++depthB; continue; }
            if (w == "}") {
                if (--depthB == 0) break;
                if (depthB == 1) inStates = false;
                continue;
            }
            if (depthB == 1) {
                if (w.compare("states", Qt::CaseInsensitive) == 0) inStates = true;
                else if (w.compare("radius", Qt::CaseInsensitive) == 0 && i + 1 < t.size()) a.radius = t[i + 1].text.toDouble();
                else if (w.compare("MONSTER", Qt::CaseInsensitive) == 0) a.hasAngles = true;
            } else if (depthB == 2 && inStates) {
                if (i + 1 < t.size() && t[i + 1].text == ":") {
                    if (w.compare("Spawn", Qt::CaseInsensitive) == 0 && a.sprite.isEmpty()) afterSpawn = true;
                    ++i;
                    continue;
                }
                if (afterSpawn) {
                    afterSpawn = false;
                    if (w.size() == 4 && i + 1 < t.size() && !t[i + 1].text.isEmpty() &&
                        w.compare("goto", Qt::CaseInsensitive) != 0 && w.compare("stop", Qt::CaseInsensitive) != 0)
                        a.sprite = (w + t[i + 1].text.left(1)).toUpper();
                }
            }
        }
        if (m_actorIndex.contains(a.name.toLower())) continue;
        m_actorIndex.insert(a.name.toLower(), m_actors.size());
        m_actors.push_back(a);
    }
}

void GameData::resolveActors()
{
    // Inherit sprite / radius / angles from parents.
    for (int pass = 0; pass < 8; ++pass)
        for (ActorDef &a : m_actors) {
            if (a.parent.isEmpty()) continue;
            int p = m_actorIndex.value(a.parent.toLower(), -1);
            if (p < 0) continue;
            const ActorDef &par = m_actors[p];
            if (a.sprite.isEmpty()) a.sprite = par.sprite;
            if (a.radius == 0) a.radius = par.radius;
            if (par.hasAngles || par.name == "WolfensteinMonster") a.hasAngles = true;
        }
    for (ActorDef &a : m_actors)
        if (a.name == "PatrolPoint") a.hasAngles = true;
    // Keep only placeable actors: specials and those with an editor number.
    QVector<ActorDef> keep;
    for (const ActorDef &a : m_actors)
        if (a.special || a.ednum >= 0) keep.push_back(a);
    m_actors = keep;
    m_actorIndex.clear();
    for (int i = 0; i < m_actors.size(); ++i) m_actorIndex.insert(m_actors[i].name.toLower(), i);
}

void GameData::loadXlatTiles(const QString &rel, int depth)
{
    if (depth > 8) return;
    const QVector<DefTok> t = tokenize(readDef(rel));
    for (int i = 0; i < t.size(); ++i) {
        if (!t[i].isString && t[i].text == "include" && i + 1 < t.size() && t[i + 1].isString) {
            loadXlatTiles(t[i + 1].text, depth + 1);
            ++i;
            continue;
        }
        if (t[i].isString || t[i].text != "tile" || i + 2 >= t.size() || t[i + 2].text != "{") continue;
        bool ok = false;
        int num = t[i + 1].text.toInt(&ok);
        if (!ok) continue;
        uwmf::TileDef td;
        i += 3;
        for (; i + 2 < t.size() && t[i].text != "}"; ++i) {
            QString key = t[i].text.toLower();
            if (t[i + 1].text != "=") continue;
            const QString &v = t[i + 2].text;
            bool b = v.compare("true", Qt::CaseInsensitive) == 0;
            if (key == "texturenorth") td.textureNorth = v.toStdString();
            else if (key == "texturesouth") td.textureSouth = v.toStdString();
            else if (key == "textureeast") td.textureEast = v.toStdString();
            else if (key == "texturewest") td.textureWest = v.toStdString();
            else if (key == "offsetvertical") td.offsetVertical = b;
            else if (key == "offsethorizontal") td.offsetHorizontal = b;
            i += 2;
        }
        m_xlatTiles.insert(num, td);
    }
}

std::vector<uwmf::TileDef> GameData::classicTilePalette() const
{
    std::vector<uwmf::TileDef> out;
    auto has = [&](const std::string &tex) { return !m_hasImages || m_walls.contains(QString::fromStdString(tex).toUpper()); };
    for (auto it = m_xlatTiles.cbegin(); it != m_xlatTiles.cend(); ++it) {
        uwmf::TileDef td = it.value();
        if (td.isDoor()) continue; // door tiles are added below with clearer names
        if (!has(td.textureNorth)) continue;
        QString c = stripFaceSuffix(textureComment(QString::fromStdString(td.textureNorth)));
        td.editorName = (c.isEmpty() ? QString::fromStdString(td.textureNorth) : c).toStdString();
        bool dup = false;
        for (const auto &e : out) {
            uwmf::TileDef a = e;
            a.editorName = td.editorName;
            if (a == td) dup = true;
        }
        if (!dup) out.push_back(td);
    }
    using uwmf::DoorKind;
    for (DoorKind k : {DoorKind::Normal, DoorKind::GoldKey, DoorKind::Elevator})
        for (bool ns : {false, true}) {
            uwmf::TileDef d = uwmf::makeDoorTile(k, ns);
            if (has(d.textureNorth) && has(d.textureEast)) out.push_back(d);
        }
    return out;
}

QImage GameData::wallImage(const QString &name) const { return m_walls.value(name.toUpper()); }

QImage GameData::textureImage(const QString &name) const
{
    if (name.startsWith('#')) {
        QColor c(name);
        if (!c.isValid()) return {};
        QImage img(8, 8, QImage::Format_RGB32);
        img.fill(c);
        return img;
    }
    return wallImage(name);
}

QColor GameData::textureColor(const QString &name) const
{
    if (name.startsWith('#')) return QColor(name);
    auto it = m_avgColor.constFind(name.toUpper());
    if (it != m_avgColor.cend()) return *it;
    QImage img = wallImage(name);
    QColor c(128, 128, 128);
    if (!img.isNull()) {
        QImage s = img.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        c = s.pixelColor(0, 0);
    } else if (!name.isEmpty()) {
        // Stable pseudo-color for unknown names so tiles stay distinguishable.
        uint h = qHash(name.toUpper());
        c = QColor::fromHsv(int(h % 360), 90, 150);
    }
    m_avgColor.insert(name.toUpper(), c);
    return c;
}

QString GameData::textureComment(const QString &name) const { return m_textureComments.value(name.toUpper()); }

QImage GameData::spriteImage(const QString &lumpName) const { return m_sprites.value(lumpName.toUpper()); }

const ActorDef *GameData::actor(const QString &name) const
{
    int i = m_actorIndex.value(name.toLower(), -1);
    return i >= 0 ? &m_actors[i] : nullptr;
}

QImage GameData::actorImage(const QString &name) const
{
    auto it = m_actorImageCache.constFind(name.toLower());
    if (it != m_actorImageCache.cend()) return *it;
    QImage img;
    if (const ActorDef *a = actor(name); a && a->sprite.size() == 5) {
        img = spriteImage(a->sprite + "0");
        if (img.isNull()) img = spriteImage(a->sprite + "1");
        if (!img.isNull()) {
            // Crop to the opaque area so small sprites are readable.
            int x0 = 64, y0 = 64, x1 = -1, y1 = -1;
            for (int y = 0; y < img.height(); ++y)
                for (int x = 0; x < img.width(); ++x)
                    if (qAlpha(img.pixel(x, y))) {
                        x0 = std::min(x0, x); y0 = std::min(y0, y);
                        x1 = std::max(x1, x); y1 = std::max(y1, y);
                    }
            if (x1 >= x0) {
                int w = x1 - x0 + 1, h = y1 - y0 + 1, s = std::max(w, h);
                QImage sq(s, s, QImage::Format_ARGB32);
                sq.fill(Qt::transparent);
                QPainter p(&sq);
                p.drawImage((s - w) / 2, (s - h) / 2, img.copy(x0, y0, w, h));
                p.end();
                img = sq;
            }
        }
    }
    m_actorImageCache.insert(name.toLower(), img);
    return img;
}

QColor GameData::actorColor(const QString &name) const
{
    const ActorDef *a = actor(name);
    return a ? categoryColor(a->category) : QColor(255, 0, 255);
}

std::set<std::string> GameData::knownThingTypes() const
{
    std::set<std::string> r;
    for (const ActorDef &a : m_actors) r.insert(a.name.toLower().toStdString());
    return r;
}

std::set<std::string> GameData::knownTextures() const
{
    std::set<std::string> r;
    if (!m_hasImages) return r;
    for (auto it = m_walls.cbegin(); it != m_walls.cend(); ++it) r.insert(it.key().toStdString());
    return r;
}
