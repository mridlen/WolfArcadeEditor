#include "Tools.h"
#include "Specials.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <queue>

namespace uwmf {

std::string lower(std::string s)
{
    for (char &c : s) c = char(std::tolower((unsigned char)c));
    return s;
}
std::string upper(std::string s)
{
    for (char &c : s) c = char(std::toupper((unsigned char)c));
    return s;
}

namespace {
bool isAction(const std::string &a, const char *name) { return lower(a) == lower(name); }
bool isDoorAction(const std::string &a)
{
    return isAction(a, "Door_Open") || isAction(a, "Door_Elevator");
}
bool isPushwallAction(const std::string &a)
{
    return isAction(a, "Pushwall_Move") || isAction(a, "Pushwall_MoveNoStop");
}

// Cells targeted by triggers whose action matches pred: arg0 == 0 means the
// trigger's own tile, otherwise every cell carrying that tag.
std::vector<bool> targetedCells(const Map &m, int plane, bool (*pred)(const std::string &))
{
    std::vector<bool> r(size_t(m.width) * m.height, false);
    std::set<int> tags;
    for (const Trigger &t : m.triggers) {
        if (t.z != plane || !pred(t.action)) continue;
        if (t.arg[0] == 0) {
            if (m.inBounds(t.x, t.y)) r[size_t(t.y) * m.width + t.x] = true;
        } else
            tags.insert(t.arg[0]);
    }
    if (!tags.empty())
        for (size_t i = 0; i < r.size(); ++i)
            if (m.planes[plane].cells[i].tag && tags.count(m.planes[plane].cells[i].tag)) r[i] = true;
    return r;
}
} // namespace

bool isDoorCell(const Map &m, int plane, int x, int y)
{
    if (!m.inBounds(x, y)) return false;
    const TileDef *t = m.tileAt(plane, x, y);
    if (t && t->isDoor()) return true;
    return targetedCells(m, plane, isDoorAction)[size_t(y) * m.width + x];
}

std::vector<bool> doorCells(const Map &m, int plane)
{
    std::vector<bool> door = targetedCells(m, plane, isDoorAction);
    const auto &cells = m.planes[plane].cells;
    for (size_t i = 0; i < door.size(); ++i) {
        const int t = cells[i].tile;
        if (t >= 0 && t < (int)m.tiles.size() && m.tiles[t].isDoor()) door[i] = true;
    }
    return door;
}

int autoZones(Map &m, int plane)
{
    if (plane < 0 || plane >= (int)m.planes.size()) return 0;
    const int W = m.width, H = m.height;
    std::vector<bool> door = doorCells(m, plane);
    std::vector<bool> push = targetedCells(m, plane, isPushwallAction);
    auto &cells = m.planes[plane].cells;
    auto open = [&](int i) {
        int t = cells[i].tile;
        return (t < 0 || t >= (int)m.tiles.size()) && !door[i];
    };

    std::vector<int> zone(W * H, -1);
    int next = 0;
    for (int start = 0; start < W * H; ++start) {
        if (zone[start] != -1 || !open(start)) continue;
        std::queue<int> q;
        q.push(start);
        zone[start] = next;
        while (!q.empty()) {
            int i = q.front();
            q.pop();
            int x = i % W, y = i / W;
            const int nx[4] = {x + 1, x, x - 1, x}, ny[4] = {y, y - 1, y, y + 1};
            for (int k = 0; k < 4; ++k) {
                if (nx[k] < 0 || ny[k] < 0 || nx[k] >= W || ny[k] >= H) continue;
                int j = ny[k] * W + nx[k];
                if (zone[j] == -1 && open(j)) {
                    zone[j] = next;
                    q.push(j);
                }
            }
        }
        ++next;
    }
    // Pushwall cells (and their path) behave like fill zones in the classic
    // converter: take the first adjacent zone.
    for (int i = 0; i < W * H; ++i) {
        if (!push[i] || zone[i] != -1) continue;
        int x = i % W, y = i / W;
        const int nx[4] = {x + 1, x, x - 1, x}, ny[4] = {y, y - 1, y, y + 1};
        for (int k = 0; k < 4 && zone[i] == -1; ++k)
            if (nx[k] >= 0 && ny[k] >= 0 && nx[k] < W && ny[k] < H && zone[ny[k] * W + nx[k]] >= 0 &&
                !push[ny[k] * W + nx[k]])
                zone[i] = zone[ny[k] * W + nx[k]];
    }
    for (int i = 0; i < W * H; ++i) cells[i].zone = zone[i];
    m.zones.assign(std::max(1, next), ZoneDef{});
    // Other planes may reference zones beyond the new count.
    for (int p = 0; p < (int)m.planes.size(); ++p)
        if (p != plane)
            for (Cell &c : m.planes[p].cells)
                if (c.zone >= (int)m.zones.size()) c.zone = -1;
    return next;
}

TileDef makeDoorTile(DoorKind kind, bool northSouth)
{
    std::string face;
    const char *label = "Door";
    switch (kind) {
    case DoorKind::Normal: face = "DOOR1"; label = "Door"; break;
    case DoorKind::GoldKey:
    case DoorKind::SilverKey: face = "DOOR3"; label = "Locked door"; break;
    case DoorKind::Elevator: face = "DOOR2"; label = "Elevator door"; break;
    }
    TileDef t;
    if (!northSouth) {
        // East-west passage (xlat tile 90): door faces E/W, slot on N/S.
        t.textureNorth = t.textureSouth = "SLOT1_1";
        t.textureEast = t.textureWest = face + "_2";
        t.offsetVertical = true;
    } else {
        // North-south passage (xlat tile 91).
        t.textureNorth = t.textureSouth = face + "_1";
        t.textureEast = t.textureWest = "SLOT1_2";
        t.offsetHorizontal = true;
    }
    t.editorName = std::string(label) + (northSouth ? " N/S" : " E/W");
    return t;
}

Trigger makeDoorTrigger(DoorKind kind, bool northSouth, int x, int y, int z)
{
    Trigger t;
    t.x = x;
    t.y = y;
    t.z = z;
    t.action = "Door_Open";
    t.arg[1] = 16;
    t.arg[2] = 300;
    t.arg[3] = kind == DoorKind::GoldKey ? 1 : kind == DoorKind::SilverKey ? 2 : 0;
    t.arg[4] = northSouth ? 1 : 0;
    t.playerUse = true;
    t.monsterUse = true;
    t.repeatable = true;
    if (northSouth) t.activateEast = t.activateWest = false;
    else t.activateNorth = t.activateSouth = false;
    return t;
}

Trigger makePushwallTrigger(int x, int y, int z)
{
    Trigger t;
    t.x = x;
    t.y = y;
    t.z = z;
    t.action = "Pushwall_Move";
    t.arg[1] = 8;
    t.arg[2] = 2;
    t.arg[3] = 2;
    t.playerUse = true;
    t.secret = true;
    return t;
}

Trigger makeExitTrigger(bool secret, int x, int y, int z)
{
    Trigger t;
    t.x = x;
    t.y = y;
    t.z = z;
    t.action = secret ? "Exit_Secret" : "Exit_Normal";
    t.playerUse = true;
    return t;
}

bool guessNorthSouth(const Map &m, int plane, int x, int y)
{
    bool ew = !m.isSolid(plane, x - 1, y) && !m.isSolid(plane, x + 1, y);
    bool ns = !m.isSolid(plane, x, y - 1) && !m.isSolid(plane, x, y + 1);
    if (ns && !ew) return true;
    if (ew && !ns) return false;
    // Ambiguous: prefer the axis whose sides are walls.
    bool wallsEW = m.isSolid(plane, x - 1, y) && m.isSolid(plane, x + 1, y);
    return wallsEW;
}

void faceTriggerToOpenSides(const Map &m, Trigger &t)
{
    t.activateEast = !m.isSolid(t.z, t.x + 1, t.y);
    t.activateWest = !m.isSolid(t.z, t.x - 1, t.y);
    t.activateNorth = !m.isSolid(t.z, t.x, t.y - 1);
    t.activateSouth = !m.isSolid(t.z, t.x, t.y + 1);
    if (!t.activateEast && !t.activateWest && !t.activateNorth && !t.activateSouth)
        t.activateEast = t.activateWest = t.activateNorth = t.activateSouth = true;
}

int findTile(const Map &m, const TileDef &t)
{
    for (int i = 0; i < (int)m.tiles.size(); ++i) {
        TileDef a = m.tiles[i];
        a.editorName = t.editorName;
        if (a == t) return i;
    }
    return -1;
}

int ensureTile(Map &m, const TileDef &t)
{
    int i = findTile(m, t);
    if (i >= 0) return i;
    m.tiles.push_back(t);
    return int(m.tiles.size()) - 1;
}

std::vector<Problem> validate(const Map &m, const ValidationContext &ctx)
{
    std::vector<Problem> out;
    auto add = [&](Problem::Severity s, std::string msg, int x = -1, int y = -1) {
        out.push_back({s, std::move(msg), x, y});
    };
    auto pos = [](int x, int y) { return " at (" + std::to_string(x) + ", " + std::to_string(y) + ")"; };

    std::vector<bool> door0 = m.planes.empty() ? std::vector<bool>() : doorCells(m, 0);
    // Things
    int p1 = 0;
    for (size_t i = 0; i < m.things.size(); ++i) {
        const Thing &t = m.things[i];
        int tx = (int)std::floor(t.x), ty = (int)std::floor(t.y);
        if (lower(t.type) == "$player1start") ++p1;
        if (t.type.empty()) add(Problem::Error, "Thing #" + std::to_string(i) + " has no type" + pos(tx, ty), tx, ty);
        if (!m.inBounds(tx, ty)) {
            add(Problem::Error, "Thing \"" + t.type + "\" is outside the map" + pos(tx, ty));
            continue;
        }
        if (!t.skill[0] && !t.skill[1] && !t.skill[2] && !t.skill[3])
            add(Problem::Warning, "\"" + t.type + "\" has no skill flags and will never spawn" + pos(tx, ty), tx, ty);
        if (m.isSolid(0, tx, ty) && !door0[size_t(ty) * m.width + tx])
            add(Problem::Warning, "\"" + t.type + "\" is inside a wall" + pos(tx, ty), tx, ty);
        if (!ctx.knownThingTypes.empty() && !t.type.empty() && t.type[0] != '$' &&
            !std::all_of(t.type.begin(), t.type.end(), ::isdigit) && !ctx.knownThingTypes.count(lower(t.type)))
            add(Problem::Warning, "Unknown thing type \"" + t.type + "\"" + pos(tx, ty), tx, ty);
    }
    if (p1 == 0) add(Problem::Error, "No $Player1Start: the map cannot be played");
    if (p1 > 1) add(Problem::Warning, std::to_string(p1) + " $Player1Start things (only one is used)");

    // Cells
    const int W = m.width, H = m.height;
    for (int pl = 0; pl < (int)m.planes.size(); ++pl) {
        int noSector = 0, noZone = 0, fx = -1, fy = -1, zx = -1, zy = -1;
        std::vector<bool> door = doorCells(m, pl);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const Cell &c = m.planes[pl].cells[size_t(y) * W + x];
                bool open = c.tile < 0;
                if ((open || door[y * W + x]) && c.sector < 0) {
                    if (!noSector++) { fx = x; fy = y; }
                }
                if (open && !door[y * W + x] && c.zone < 0) {
                    if (!noZone++) { zx = x; zy = y; }
                }
            }
        if (noSector)
            add(Problem::Warning,
                std::to_string(noSector) + " open cell(s) have no sector (no floor/ceiling)" + pos(fx, fy), fx, fy);
        if (noZone)
            add(Problem::Warning,
                std::to_string(noZone) + " open cell(s) have no zone; enemies there won't hear gunfire. "
                                         "Use Map > Auto-assign Zones" + pos(zx, zy),
                zx, zy);
    }

    // Door tiles need a trigger
    std::set<int> doorTags;
    std::set<std::pair<int, int>> doorTriggerSpots;
    for (const Trigger &t : m.triggers)
        if (isDoorAction(t.action)) {
            if (t.arg[0]) doorTags.insert(t.arg[0]);
            else doorTriggerSpots.insert({t.x, t.y});
        }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const TileDef *td = m.tileAt(0, x, y);
            if (!td || !td->isDoor()) continue;
            const Cell &c = m.cell(0, x, y);
            if (!doorTriggerSpots.count({x, y}) && !(c.tag && doorTags.count(c.tag)))
                add(Problem::Warning, "Door tile has no Door_Open trigger and can't be opened" + pos(x, y), x, y);
        }

    // Triggers
    std::set<int> cellTags;
    for (const Plane &p : m.planes)
        for (const Cell &c : p.cells)
            if (c.tag) cellTags.insert(c.tag);
    for (const Trigger &t : m.triggers) {
        if (!m.inBounds(t.x, t.y) || t.z < 0 || t.z >= (int)m.planes.size()) {
            add(Problem::Error, "Trigger \"" + t.action + "\" is outside the map" + pos(t.x, t.y));
            continue;
        }
        const SpecialInfo *si = findSpecial(t.action);
        if (!si && !std::all_of(t.action.begin(), t.action.end(), ::isdigit))
            add(Problem::Warning, "Unknown trigger action \"" + t.action + "\"" + pos(t.x, t.y), t.x, t.y);
        if (!t.playerUse && !t.playerCross && !t.monsterUse)
            add(Problem::Warning, "Trigger \"" + t.action + "\" has no activation (use/cross/monster)" + pos(t.x, t.y),
                t.x, t.y);
        if (!t.activateNorth && !t.activateSouth && !t.activateEast && !t.activateWest)
            add(Problem::Warning, "Trigger \"" + t.action + "\" has every side disabled" + pos(t.x, t.y), t.x, t.y);
        bool usesTag = si && (isDoorAction(t.action) || isPushwallAction(t.action));
        if (usesTag && t.arg[0] && !cellTags.count(t.arg[0]))
            add(Problem::Warning, "Trigger targets tag " + std::to_string(t.arg[0]) + " but no cell has that tag" +
                                      pos(t.x, t.y),
                t.x, t.y);
        if (t.playerUse && t.arg[0] == 0 && usesTag && !m.isSolid(t.z, t.x, t.y))
            add(Problem::Warning, "\"" + t.action + "\" on open floor with tag 0 has nothing to act on" + pos(t.x, t.y),
                t.x, t.y);
    }

    // Textures
    if (!ctx.knownTextures.empty()) {
        std::set<std::string> reported;
        auto check = [&](const std::string &tex, const std::string &where) {
            if (tex.empty() || tex[0] == '#' || ctx.knownTextures.count(upper(tex)) || reported.count(upper(tex)))
                return;
            reported.insert(upper(tex));
            add(Problem::Info, "Texture \"" + tex + "\" (" + where + ") isn't in the loaded game data");
        };
        for (size_t i = 0; i < m.tiles.size(); ++i) {
            const TileDef &t = m.tiles[i];
            std::string w = "tile " + std::to_string(i);
            check(t.textureNorth, w);
            check(t.textureSouth, w);
            check(t.textureEast, w);
            check(t.textureWest, w);
        }
    }
    if (m.width * m.height > 0 && m.tiles.empty()) add(Problem::Info, "The tile palette is empty");
    return out;
}

} // namespace uwmf
