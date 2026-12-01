// Drives MapView with real input events and checks the resulting map.
#include "Tools.h"
#include "Uwmf.h"
#include "res/GameData.h"
#include "ui/Document.h"
#include "ui/MapView.h"

#include <QApplication>
#include <QTest>

#include <cstdio>

using namespace uwmf;

static int failures = 0;
#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            qWarning("%s:%d: CHECK failed: %s", __FILE__, __LINE__, #c);          \
            ++failures;                                                           \
        }                                                                         \
    } while (0)

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    GameData data;
    data.load(QString(), QString()); // bundled definitions, no images
    CHECK(!data.actors().isEmpty());
    auto palette = data.classicTilePalette();
    CHECK(palette.size() > 40);

    Document doc;
    MapView view(&doc, &data);
    view.resize(800, 800);
    view.show();
    doc.reset(makeNewMap(16, 16, palette, 0, SectorDef{}));
    QTest::qWait(50);
    view.zoomToFit();
    const Map &m = doc.map();
    auto at = [&](int x, int y) { return view.cellCenter(x, y); };

    // Pencil stroke paints a continuous line.
    view.setMode(EditMode::Tiles);
    view.currentTile = 3;
    QTest::mousePress(&view, Qt::LeftButton, {}, at(3, 3));
    QTest::mouseMove(&view, at(6, 3));
    QTest::mouseRelease(&view, Qt::LeftButton, {}, at(6, 3));
    for (int x = 3; x <= 6; ++x) CHECK(m.cell(0, x, 3).tile == 3);
    CHECK(doc.undoStack()->count() == 1);

    // Right click erases to open floor with a sector and zone.
    QTest::mouseClick(&view, Qt::RightButton, {}, at(4, 3));
    CHECK(m.cell(0, 4, 3).tile == -1);
    CHECK(m.cell(0, 4, 3).sector == 0);
    CHECK(m.cell(0, 4, 3).zone >= 0);
    doc.undoStack()->undo();
    CHECK(m.cell(0, 4, 3).tile == 3);
    doc.undoStack()->redo();
    CHECK(m.cell(0, 4, 3).tile == -1);

    // Solid rectangle (Ctrl) builds a dividing wall at x=8.
    view.setTool(PaintTool::Rect);
    view.currentTile = 0;
    QTest::mousePress(&view, Qt::LeftButton, Qt::ControlModifier, at(8, 1));
    QTest::mouseMove(&view, at(8, 14));
    QTest::mouseRelease(&view, Qt::LeftButton, Qt::ControlModifier, at(8, 14));
    for (int y = 1; y <= 14; ++y) CHECK(m.cell(0, 8, y).tile == 0);

    // Painting a door tile turns it to fit and adds its trigger.
    int doorNS = -1;
    for (int i = 0; i < (int)m.tiles.size(); ++i)
        if (m.tiles[i].offsetHorizontal) { doorNS = i; break; }
    CHECK(doorNS >= 0);
    view.setTool(PaintTool::Pencil);
    view.currentTile = doorNS; // the N/S variant; the corridor here runs E/W
    QTest::mouseClick(&view, Qt::LeftButton, {}, at(8, 7));
    const TileDef *d = m.tileAt(0, 8, 7);
    CHECK(d && d->offsetVertical && !d->offsetHorizontal);
    auto trig = m.triggersAt(8, 7, 0);
    CHECK(trig.size() == 1);
    if (trig.size() == 1) {
        const Trigger &t = m.triggers[trig[0]];
        CHECK(lower(t.action) == "door_open" && t.arg[4] == 0 && t.playerUse && !t.activateNorth && t.activateEast);
    }
    // Erasing the door removes its trigger.
    QTest::mouseClick(&view, Qt::RightButton, {}, at(8, 7));
    CHECK(m.triggersAt(8, 7, 0).empty());
    doc.undoStack()->undo();
    CHECK(m.triggersAt(8, 7, 0).size() == 1);

    // Things: click to place, drag to move, one undo step per drag.
    view.setMode(EditMode::Things);
    view.thingTemplate.type = "$Player1Start";
    QTest::mouseClick(&view, Qt::LeftButton, {}, at(2, 2));
    CHECK(m.things.size() == 1 && m.things[0].x == 2.5 && m.things[0].y == 2.5);
    int before = doc.undoStack()->index();
    QTest::mousePress(&view, Qt::LeftButton, {}, at(2, 2));
    QTest::mouseMove(&view, at(3, 3));
    QTest::mouseMove(&view, at(5, 5));
    QTest::mouseRelease(&view, Qt::LeftButton, {}, at(5, 5));
    CHECK(m.things[0].x == 5.5 && m.things[0].y == 5.5);
    CHECK(doc.undoStack()->index() == before + 1);
    QTest::keyClick(&view, Qt::Key_Q);
    CHECK(m.things[0].angle == 135);
    view.thingTemplate.type = "Guard";
    QTest::mouseClick(&view, Qt::LeftButton, {}, at(12, 7));
    CHECK(m.things.size() == 2 && m.things[1].type == "Guard");
    QTest::keyClick(&view, Qt::Key_Delete);
    CHECK(m.things.size() == 1);
    doc.undoStack()->undo();
    CHECK(m.things.size() == 2);

    // Triggers: pushwall preset on a wall.
    view.setMode(EditMode::Triggers);
    doc.clearSelection();
    view.triggerPreset = TriggerPreset::Pushwall;
    QTest::mouseClick(&view, Qt::LeftButton, {}, at(0, 5));
    auto pw = m.triggersAt(0, 5, 0);
    CHECK(pw.size() == 1 && m.triggers[pw[0]].secret);

    // Sector fill stays inside the room.
    view.setMode(EditMode::Sectors);
    doc.edit("add sector", [](Map &mm) { mm.sectors.push_back(SectorDef{"#202020", "#101010", "dark"}); });
    view.currentSector = 1;
    view.setTool(PaintTool::Fill);
    QTest::mouseClick(&view, Qt::LeftButton, {}, at(12, 3));
    CHECK(m.cell(0, 12, 3).sector == 1);
    CHECK(m.cell(0, 2, 10).sector == 0); // other side of the wall untouched
    CHECK(m.cell(0, 8, 2).sector == 0);  // wall untouched

    // Auto zones: two rooms split by the door.
    doc.edit("zones", [](Map &mm) { autoZones(mm); });
    CHECK(m.zones.size() == 2);
    CHECK(m.cell(0, 2, 2).zone != m.cell(0, 12, 2).zone);
    auto probs = validate(m, {});
    for (auto &p : probs) qWarning("validate: %s", p.message.c_str());
    CHECK(probs.empty());

    // Round trip of everything we built.
    CHECK(parse(write(m)).map == m);

    if (failures) {
        qWarning("%d UI check(s) failed", failures);
        return 1;
    }
    std::printf("all UI tests passed\n");
    return 0;
}
