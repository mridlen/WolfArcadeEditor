// GameData.h - textures, sprites and actor definitions for the editor.
//
// Definitions (name tables, DECORATE, xlat) come from WolfArcade's
// wadsrc/static layout: either a directory the user points at, or the copy
// bundled in the editor's resources.  Images come from the user's VSWAP file.
#pragma once

#include "Map.h"

#include <QColor>
#include <QHash>
#include <QImage>
#include <QMap>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QVector>

#include <set>
#include <string>

struct ActorDef {
    QString name;
    QString parent;
    int ednum = -1;
    QString sprite;   // spawn sprite, 4 chars + frame, e.g. "GARDA"
    QString category; // from the DECORATE file
    double radius = 0;
    bool special = false; // $Player1Start etc.
    bool hasAngles = false; // monsters / player starts / patrol points
};

struct TextureInfo {
    QString name;
    QString comment; // from the name table, e.g. "Gray Stone 1 N/S"
};

class GameData {
public:
    // Game variants we know the file layout for.
    struct Variant {
        QString extension; // "WL6", "SOD", ...
        QString nameMap;   // "wl6map.txt"
        QString xlat;      // "xlat/wolf3d.txt"
        QString palette;   // "wolfpal.lmp"
    };
    static Variant variantFor(const QString &extension);

    // definitionsDir: WolfArcade "wadsrc/static" dir, or empty for bundled.
    // vswapPath: a VSWAP.* file, or empty (then colors stand in for textures).
    void load(const QString &definitionsDir, const QString &vswapPath);

    QString status() const { return m_status; }
    QStringList warnings() const { return m_warnings; }
    bool hasImages() const { return m_hasImages; }
    QString vswapPath() const { return m_vswapPath; }

    // Textures
    const QVector<TextureInfo> &wallTextures() const { return m_wallList; }
    QImage wallImage(const QString &name) const; // null if unknown
    // Any texture string the format allows: a wall name or "#RRGGBB".
    QImage textureImage(const QString &name) const;
    QColor textureColor(const QString &name) const; // average color, for small zoom
    QString textureComment(const QString &name) const;

    // Sprites and actors
    QImage spriteImage(const QString &lumpName) const;
    const QVector<ActorDef> &actors() const { return m_actors; }
    const ActorDef *actor(const QString &name) const; // case-insensitive
    QImage actorImage(const QString &name) const;     // null if none
    QColor actorColor(const QString &name) const;     // category color

    // The classic tile palette for this game, from the xlat file.
    std::vector<uwmf::TileDef> classicTilePalette() const;

    std::set<std::string> knownThingTypes() const;
    std::set<std::string> knownTextures() const;

private:
    QByteArray readDef(const QString &rel) const;
    void loadNameMap(const QByteArray &text);
    void loadVswap(const QString &path);
    void loadDecorate(const QString &rel, const QString &category, int depth = 0);
    void loadXlatTiles(const QString &rel, int depth = 0);
    void resolveActors();

    QString m_defsDir;
    QString m_vswapPath;
    QString m_status;
    QStringList m_warnings;
    bool m_hasImages = false;
    Variant m_variant;
    QVector<QRgb> m_palette;

    QStringList m_textureNames, m_spriteNames; // index -> name, from name map
    QHash<QString, QString> m_textureComments;
    QVector<TextureInfo> m_wallList;
    QHash<QString, QImage> m_walls;   // upper-case name
    QHash<QString, QImage> m_sprites; // upper-case lump name
    mutable QHash<QString, QColor> m_avgColor;
    mutable QHash<QString, QImage> m_actorImageCache;

    QVector<ActorDef> m_actors;
    QHash<QString, int> m_actorIndex; // lower-case
    QMap<int, uwmf::TileDef> m_xlatTiles;
};
