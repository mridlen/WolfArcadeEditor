#include "Document.h"

#include <QFileInfo>
#include <QUndoCommand>

#include <algorithm>
#include <queue>

// Undo by whole-map snapshots.  A 64x64 map is ~70 KB, so this is cheap and
// can't get out of sync the way per-operation inverse commands can.
class SnapshotCommand : public QUndoCommand {
public:
    SnapshotCommand(Document *d, uwmf::Map before, uwmf::Map after, const QString &text)
        : QUndoCommand(text), doc(d), before(std::move(before)), after(std::move(after)) {}
    void undo() override { apply(before); }
    void redo() override
    {
        if (first) { first = false; return; } // already applied when pushed
        apply(after);
    }

private:
    void apply(const uwmf::Map &m)
    {
        doc->m_map = m;
        if (doc->m_plane >= (int)m.planes.size()) doc->m_plane = 0;
        doc->sanitizeSelection();
        emit doc->changed();
        emit doc->selectionChanged();
    }
    Document *doc;
    uwmf::Map before, after;
    bool first = true;
};

Document::Document(QObject *parent) : QObject(parent)
{
    m_undo.setUndoLimit(300);
}

bool Document::isTextFile() const
{
    if (filePath.isEmpty()) return false;
    return QFileInfo(filePath).suffix().compare("wad", Qt::CaseInsensitive) != 0;
}

void Document::reset(const uwmf::Map &m)
{
    m_map = m;
    m_plane = 0;
    m_editDepth = 0;
    selectedThings.clear();
    selectedTriggers.clear();
    m_undo.clear();
    emit resetDone();
    emit changed();
    emit selectionChanged();
}

void Document::beginEdit(const QString &text)
{
    if (m_editDepth++ == 0) {
        m_before = m_map;
        m_editText = text;
    }
}

void Document::endEdit()
{
    if (m_editDepth == 0) return;
    if (--m_editDepth > 0) return;
    if (!(m_before == m_map)) {
        m_undo.push(new SnapshotCommand(this, std::move(m_before), m_map, m_editText));
        m_before = uwmf::Map();
    }
    sanitizeSelection();
    emit changed();
}

void Document::setCurrentPlane(int p)
{
    if (p < 0 || p >= (int)m_map.planes.size() || p == m_plane) return;
    m_plane = p;
    clearSelection();
    emit planeChanged();
    emit changed();
}

void Document::paintTile(int x, int y, int tile, int sectorForOpen)
{
    if (!m_map.inBounds(x, y)) return;
    uwmf::Cell &c = m_map.cell(m_plane, x, y);
    const uwmf::TileDef *oldDef = m_map.tileAt(m_plane, x, y);
    const bool wasDoor = oldDef && oldDef->isDoor();

    if (tile >= 0 && tile < (int)m_map.tiles.size() && m_map.tiles[tile].isDoor()) {
        // Doors: pick the variant that fits the corridor and add the trigger.
        uwmf::TileDef want = m_map.tiles[tile];
        bool ns = uwmf::guessNorthSouth(m_map, m_plane, x, y);
        bool wantNs = want.offsetHorizontal;
        if (ns != wantNs) {
            // Swap to the other orientation of the same door.
            uwmf::TileDef flipped = want;
            std::swap(flipped.offsetVertical, flipped.offsetHorizontal);
            std::swap(flipped.textureNorth, flipped.textureEast);
            std::swap(flipped.textureSouth, flipped.textureWest);
            auto fixSuffix = [](std::string &s, char from, char to) {
                if (s.size() > 2 && s[s.size() - 2] == '_' && s.back() == from) s.back() = to;
            };
            for (std::string *s : {&flipped.textureNorth, &flipped.textureSouth}) fixSuffix(*s, '2', '1');
            for (std::string *s : {&flipped.textureEast, &flipped.textureWest}) fixSuffix(*s, '1', '2');
            std::string name = flipped.editorName;
            if (auto p = name.rfind(wantNs ? " N/S" : " E/W"); p != std::string::npos)
                name.replace(p, 4, ns ? " N/S" : " E/W");
            flipped.editorName = name;
            int idx = uwmf::findTile(m_map, flipped);
            if (idx < 0) {
                m_map.tiles.push_back(flipped);
                idx = int(m_map.tiles.size()) - 1;
            }
            tile = idx;
        }
        uwmf::Cell &cc = m_map.cell(m_plane, x, y);
        cc.tile = tile;
        cc.zone = -1;
        if (cc.sector < 0) cc.sector = sectorForOpen;
        bool hasTrig = false;
        for (uwmf::Trigger &t : m_map.triggers)
            if (t.x == x && t.y == y && t.z == m_plane && uwmf::lower(t.action) == "door_open" && t.arg[0] == 0) {
                // Re-orient an existing trigger.
                t.arg[4] = (t.arg[4] & ~1) | (ns ? 1 : 0);
                t.activateNorth = t.activateSouth = ns;
                t.activateEast = t.activateWest = !ns;
                hasTrig = true;
            }
        if (!hasTrig) {
            // Lock type from the texture: DOOR3 is the classic locked door.
            uwmf::DoorKind k = uwmf::DoorKind::Normal;
            std::string tex = uwmf::upper(m_map.tiles[tile].textureNorth + m_map.tiles[tile].textureEast);
            if (tex.find("DOOR3") != std::string::npos) k = uwmf::DoorKind::GoldKey;
            m_map.triggers.push_back(uwmf::makeDoorTrigger(k, ns, x, y, m_plane));
        }
        return;
    }

    if (wasDoor && !(tile >= 0 && tile < (int)m_map.tiles.size() && m_map.tiles[tile].isDoor())) {
        // Removing a door removes its own trigger.
        m_map.triggers.erase(std::remove_if(m_map.triggers.begin(), m_map.triggers.end(),
                                            [&](const uwmf::Trigger &t) {
                                                return t.x == x && t.y == y && t.z == m_plane &&
                                                       uwmf::lower(t.action) == "door_open" && t.arg[0] == 0;
                                            }),
                             m_map.triggers.end());
    }
    uwmf::Cell &c2 = m_map.cell(m_plane, x, y);
    (void)c;
    c2.tile = tile;
    if (tile < 0) {
        if (c2.sector < 0) c2.sector = sectorForOpen;
        if (c2.zone < 0 && !m_map.zones.empty()) {
            // Inherit a neighbouring zone so painted floor isn't zoneless.
            const int nx[4] = {x + 1, x - 1, x, x}, ny[4] = {y, y, y + 1, y - 1};
            for (int k = 0; k < 4 && c2.zone < 0; ++k)
                if (m_map.inBounds(nx[k], ny[k]) && m_map.cell(m_plane, nx[k], ny[k]).tile < 0)
                    c2.zone = m_map.cell(m_plane, nx[k], ny[k]).zone;
            if (c2.zone < 0) c2.zone = 0;
        }
    } else
        c2.zone = -1;
}

void Document::paintSector(int x, int y, int sector)
{
    if (m_map.inBounds(x, y)) m_map.cell(m_plane, x, y).sector = sector;
}
void Document::paintZone(int x, int y, int zone)
{
    if (m_map.inBounds(x, y)) m_map.cell(m_plane, x, y).zone = zone;
}
void Document::paintTag(int x, int y, int tag)
{
    if (m_map.inBounds(x, y)) m_map.cell(m_plane, x, y).tag = tag;
}

void Document::floodFill(int x, int y, int layer, int value, int sectorForOpen)
{
    if (!m_map.inBounds(x, y)) return;
    const int W = m_map.width, H = m_map.height;
    auto get = [&](int cx, int cy) {
        const uwmf::Cell &c = m_map.cell(m_plane, cx, cy);
        switch (layer) {
        case 0: return c.tile;
        case 1: return c.sector;
        case 2: return c.zone;
        default: return c.tag;
        }
    };
    // Sector/zone fills stay inside the open area they start in when it is
    // open floor, so filling a room doesn't leak through walls.
    const bool startOpen = m_map.cell(m_plane, x, y).tile < 0;
    const bool boundByWalls = (layer == 1 || layer == 2);
    const int start = get(x, y);
    if (start == value && layer != 1 && layer != 2) return;
    const std::vector<bool> doors = layer == 2 ? uwmf::doorCells(m_map, m_plane) : std::vector<bool>();
    std::vector<char> seen(size_t(W) * H, 0);
    std::queue<std::pair<int, int>> q;
    q.push({x, y});
    seen[size_t(y) * W + x] = 1;
    std::vector<std::pair<int, int>> region;
    while (!q.empty()) {
        auto [cx, cy] = q.front();
        q.pop();
        region.push_back({cx, cy});
        const int nx[4] = {cx + 1, cx - 1, cx, cx}, ny[4] = {cy, cy, cy + 1, cy - 1};
        for (int k = 0; k < 4; ++k) {
            if (!m_map.inBounds(nx[k], ny[k]) || seen[size_t(ny[k]) * W + nx[k]]) continue;
            if (get(nx[k], ny[k]) != start) continue;
            if (boundByWalls && ((m_map.cell(m_plane, nx[k], ny[k]).tile < 0) != startOpen)) continue;
            if (layer == 2 && doors[size_t(ny[k]) * W + nx[k]]) continue;
            seen[size_t(ny[k]) * W + nx[k]] = 1;
            q.push({nx[k], ny[k]});
        }
    }
    for (auto [cx, cy] : region) {
        switch (layer) {
        case 0: paintTile(cx, cy, value, sectorForOpen); break;
        case 1: paintSector(cx, cy, value); break;
        case 2: paintZone(cx, cy, value); break;
        default: paintTag(cx, cy, value); break;
        }
    }
}

void Document::clearSelection()
{
    if (selectedThings.isEmpty() && selectedTriggers.isEmpty()) return;
    selectedThings.clear();
    selectedTriggers.clear();
    emit selectionChanged();
}

void Document::selectThings(const QSet<int> &s)
{
    selectedThings = s;
    selectedTriggers.clear();
    emit selectionChanged();
}

void Document::selectTriggers(const QSet<int> &s)
{
    selectedTriggers = s;
    selectedThings.clear();
    emit selectionChanged();
}

void Document::deleteSelection()
{
    if (selectedThings.isEmpty() && selectedTriggers.isEmpty()) return;
    beginEdit(selectedThings.isEmpty() ? tr("Delete trigger(s)") : tr("Delete thing(s)"));
    QList<int> th = selectedThings.values(), tr_ = selectedTriggers.values();
    std::sort(th.begin(), th.end(), std::greater<int>());
    std::sort(tr_.begin(), tr_.end(), std::greater<int>());
    for (int i : th)
        if (i >= 0 && i < (int)m_map.things.size()) m_map.things.erase(m_map.things.begin() + i);
    for (int i : tr_)
        if (i >= 0 && i < (int)m_map.triggers.size()) m_map.triggers.erase(m_map.triggers.begin() + i);
    selectedThings.clear();
    selectedTriggers.clear();
    endEdit();
    emit selectionChanged();
}

int Document::nextFreeTag() const
{
    QSet<int> used;
    for (const uwmf::Plane &p : m_map.planes)
        for (const uwmf::Cell &c : p.cells)
            if (c.tag) used.insert(c.tag);
    for (const uwmf::Trigger &t : m_map.triggers)
        if (t.arg[0]) used.insert(t.arg[0]);
    int t = 1;
    while (used.contains(t)) ++t;
    return t;
}

void Document::sanitizeSelection()
{
    QSet<int> a, b;
    for (int i : selectedThings)
        if (i >= 0 && i < (int)m_map.things.size()) a.insert(i);
    for (int i : selectedTriggers)
        if (i >= 0 && i < (int)m_map.triggers.size()) b.insert(i);
    selectedThings = a;
    selectedTriggers = b;
}
