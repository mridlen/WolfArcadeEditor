#include "Map.h"

#include <algorithm>
#include <cmath>

namespace uwmf {

void Map::resize(int w, int h, const Cell &fill)
{
    for (Plane &p : planes) {
        std::vector<Cell> cells(size_t(w) * h, fill);
        for (int y = 0; y < std::min(h, height); ++y)
            for (int x = 0; x < std::min(w, width); ++x)
                cells[y * w + x] = p.cells[y * width + x];
        p.cells = std::move(cells);
    }
    width = w;
    height = h;
    things.erase(std::remove_if(things.begin(), things.end(),
                                [&](const Thing &t) { return t.x < 0 || t.y < 0 || t.x >= w || t.y >= h; }),
                 things.end());
    triggers.erase(std::remove_if(triggers.begin(), triggers.end(),
                                  [&](const Trigger &t) { return t.x < 0 || t.y < 0 || t.x >= w || t.y >= h; }),
                   triggers.end());
}

void Map::shift(int dx, int dy, const Cell &fill)
{
    for (Plane &p : planes) {
        std::vector<Cell> cells(size_t(width) * height, fill);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                int nx = x + dx, ny = y + dy;
                if (nx >= 0 && ny >= 0 && nx < width && ny < height)
                    cells[ny * width + nx] = p.cells[y * width + x];
            }
        p.cells = std::move(cells);
    }
    for (Thing &t : things) { t.x += dx; t.y += dy; }
    for (Trigger &t : triggers) { t.x += dx; t.y += dy; }
    resize(width, height, fill); // drops anything pushed out of bounds
}

std::string Map::requiredNamespace() const
{
    if (sky || skyHorizonOffset) return "ECWolf-v14";
    if (defaultLightLevel || defaultVisibility) {
        if (ns == "ECWolf-v14") return ns;
        return "ECWolf-v12";
    }
    return ns;
}

namespace {
template <typename F>
void remapCells(Map &m, F f)
{
    for (Plane &p : m.planes)
        for (Cell &c : p.cells) f(c);
}

void remapIndex(int &v, int removed)
{
    if (v == removed) v = -1;
    else if (v > removed) --v;
}

void moveIndex(int &v, int from, int to)
{
    if (v < 0) return;
    if (v == from) { v = to; return; }
    if (from < to && v > from && v <= to) --v;
    else if (from > to && v >= to && v < from) ++v;
}

template <typename T>
void moveElement(std::vector<T> &v, int from, int to)
{
    T e = v[from];
    v.erase(v.begin() + from);
    v.insert(v.begin() + to, e);
}
} // namespace

void Map::removeTile(int index)
{
    if (index < 0 || index >= (int)tiles.size()) return;
    tiles.erase(tiles.begin() + index);
    remapCells(*this, [&](Cell &c) { remapIndex(c.tile, index); });
}

void Map::removeSector(int index)
{
    if (index < 0 || index >= (int)sectors.size()) return;
    sectors.erase(sectors.begin() + index);
    remapCells(*this, [&](Cell &c) { remapIndex(c.sector, index); });
}

void Map::removeZone(int index)
{
    if (index < 0 || index >= (int)zones.size()) return;
    zones.erase(zones.begin() + index);
    remapCells(*this, [&](Cell &c) { remapIndex(c.zone, index); });
}

void Map::moveTile(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= (int)tiles.size() || to >= (int)tiles.size()) return;
    moveElement(tiles, from, to);
    remapCells(*this, [&](Cell &c) { moveIndex(c.tile, from, to); });
}

void Map::moveSector(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= (int)sectors.size() || to >= (int)sectors.size()) return;
    moveElement(sectors, from, to);
    remapCells(*this, [&](Cell &c) { moveIndex(c.sector, from, to); });
}

namespace {
template <typename Get>
int removeUnused(Map &m, int count, Get get, void (Map::*remove)(int))
{
    std::vector<bool> used(count, false);
    for (const Plane &p : m.planes)
        for (const Cell &c : p.cells) {
            int v = get(c);
            if (v >= 0 && v < count) used[v] = true;
        }
    int removed = 0;
    for (int i = count - 1; i >= 0; --i)
        if (!used[i]) { (m.*remove)(i); ++removed; }
    return removed;
}
} // namespace

int Map::removeUnusedTiles()
{
    return removeUnused(*this, (int)tiles.size(), [](const Cell &c) { return c.tile; }, &Map::removeTile);
}
int Map::removeUnusedSectors()
{
    return removeUnused(*this, (int)sectors.size(), [](const Cell &c) { return c.sector; }, &Map::removeSector);
}
int Map::removeUnusedZones()
{
    return removeUnused(*this, (int)zones.size(), [](const Cell &c) { return c.zone; }, &Map::removeZone);
}

std::vector<int> Map::triggersAt(int x, int y, int z) const
{
    std::vector<int> r;
    for (int i = 0; i < (int)triggers.size(); ++i)
        if (triggers[i].x == x && triggers[i].y == y && triggers[i].z == z) r.push_back(i);
    return r;
}

std::vector<int> Map::thingsInTile(int x, int y) const
{
    std::vector<int> r;
    for (int i = 0; i < (int)things.size(); ++i)
        if ((int)std::floor(things[i].x) == x && (int)std::floor(things[i].y) == y) r.push_back(i);
    return r;
}

Map makeNewMap(int width, int height, const std::vector<TileDef> &tilePalette, int borderTile,
               const SectorDef &sector)
{
    Map m;
    m.width = width;
    m.height = height;
    m.tiles = tilePalette;
    if (m.tiles.empty()) {
        TileDef t;
        t.textureNorth = t.textureSouth = "#808080";
        t.textureEast = t.textureWest = "#606060";
        t.editorName = "Gray";
        m.tiles.push_back(t);
        borderTile = 0;
    }
    if (borderTile < 0 || borderTile >= (int)m.tiles.size()) borderTile = 0;
    m.sectors.push_back(sector);
    m.zones.push_back({});
    Plane p;
    p.depth = 64;
    p.cells.assign(size_t(width) * height, Cell{-1, 0, 0, 0});
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (x == 0 || y == 0 || x == width - 1 || y == height - 1)
                p.cells[y * width + x] = Cell{borderTile, 0, -1, 0};
    m.planes.push_back(std::move(p));
    return m;
}

} // namespace uwmf
