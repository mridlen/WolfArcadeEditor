// Map.h - in-memory model of a UWMF map.
//
// Field names and defaults follow WolfArcade/src/gamemap.h and the parser in
// gamemap_uwmf.cpp.  This header has no Qt dependency so the format code can be
// tested and reused on its own.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace uwmf {

// Side order used by the engine (MapTile::Side): East, North, West, South.
enum Side { East = 0, North = 1, West = 2, South = 3 };

struct TileDef {
    std::string textureNorth, textureSouth, textureEast, textureWest;
    std::string textureOverhead;
    bool blockingNorth = true, blockingSouth = true, blockingEast = true, blockingWest = true;
    bool offsetVertical = false, offsetHorizontal = false;
    bool dontOverlay = false;
    int mapped = 0;
    std::string soundSequence;
    // Editor-only label; written as a comment-free unknown key "editorname"
    // which the engine skips (unknown keys are ignored).
    std::string editorName;

    bool isDoor() const { return offsetVertical || offsetHorizontal; }
    bool operator==(const TileDef &) const = default;
};

struct SectorDef {
    std::string textureFloor = "#707070";
    std::string textureCeiling = "#383838";
    std::string editorName;
    bool operator==(const SectorDef &) const = default;
};

struct ZoneDef {
    bool operator==(const ZoneDef &) const = default;
};

struct Cell {
    int tile = -1;
    int sector = -1;
    int zone = -1;
    int tag = 0;
    bool operator==(const Cell &) const = default;
};

struct Plane {
    int depth = 64;
    std::vector<Cell> cells; // row-major, width*height
    bool operator==(const Plane &) const = default;
};

struct Thing {
    double x = 0.0, y = 0.0, z = 0.0;
    int angle = 0;
    std::string type;
    bool ambush = false;
    bool patrol = false;
    std::array<bool, 4> skill{true, true, true, true}; // editor default: all skills
    bool operator==(const Thing &) const = default;
};

struct Trigger {
    int x = 0, y = 0, z = 0;
    std::string action;
    std::array<int, 5> arg{0, 0, 0, 0, 0};
    bool activateNorth = true, activateSouth = true, activateEast = true, activateWest = true;
    bool playerUse = false, playerCross = false, monsterUse = false;
    bool repeatable = false, secret = false;
    bool operator==(const Trigger &) const = default;
};

// Anything we read but don't model, kept so a load/save round-trip loses
// nothing.  Stored as already-serialized text.
struct UnknownEntry {
    std::string text;
    bool operator==(const UnknownEntry &) const = default;
};

struct Map {
    std::string ns = "Wolf3D";
    std::string name = "Untitled";
    int tileSize = 64;
    int width = 64;
    int height = 64;
    std::optional<int> defaultLightLevel;
    std::optional<double> defaultVisibility;
    std::optional<std::string> sky;
    std::optional<int> skyHorizonOffset;

    std::vector<TileDef> tiles;
    std::vector<SectorDef> sectors;
    std::vector<ZoneDef> zones;
    std::vector<Plane> planes;
    std::vector<Thing> things;
    std::vector<Trigger> triggers;

    std::vector<UnknownEntry> unknownHeader; // unknown top-level assignments
    std::vector<UnknownEntry> unknownBlocks; // unknown top-level blocks

    bool operator==(const Map &) const = default;

    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }
    Cell &cell(int plane, int x, int y) { return planes[plane].cells[y * width + x]; }
    const Cell &cell(int plane, int x, int y) const { return planes[plane].cells[y * width + x]; }

    const TileDef *tileAt(int plane, int x, int y) const {
        int t = cell(plane, x, y).tile;
        return (t >= 0 && t < (int)tiles.size()) ? &tiles[t] : nullptr;
    }
    bool isSolid(int plane, int x, int y) const {
        if (!inBounds(x, y)) return true;
        return tileAt(plane, x, y) != nullptr;
    }

    // Resize to w*h, keeping existing cells anchored at the top-left.
    void resize(int w, int h, const Cell &fill);
    // Shift all content by (dx,dy) tiles (cells, things, triggers).
    void shift(int dx, int dy, const Cell &fill);

    // The namespace the map needs given the optional keys in use.
    std::string requiredNamespace() const;

    // Palette maintenance.  Each keeps all planemap references consistent.
    void removeTile(int index);
    void removeSector(int index);
    void removeZone(int index);
    void moveTile(int from, int to);
    void moveSector(int from, int to);
    // Drop palette entries no cell uses.  Returns how many were removed.
    int removeUnusedTiles();
    int removeUnusedSectors();
    int removeUnusedZones();

    std::vector<int> triggersAt(int x, int y, int z) const;
    std::vector<int> thingsInTile(int x, int y) const;
};

// A fresh map: walls around the border, one sector, one plane.
Map makeNewMap(int width, int height, const std::vector<TileDef> &tilePalette,
               int borderTile, const SectorDef &sector);

} // namespace uwmf
