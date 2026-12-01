// Builds a small playable map with the same core calls the editor uses:
// two rooms joined by a door, a secret pushwall, an elevator switch.
// Usage: make_sample out.wad
#include "Map.h"
#include "Tools.h"
#include "Uwmf.h"
#include "Wad.h"

#include <cstdio>

using namespace uwmf;

int main(int argc, char **argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: make_sample out.wad\n");
        return 1;
    }
    TileDef stone;
    stone.textureNorth = stone.textureSouth = "GSTONEA1";
    stone.textureEast = stone.textureWest = "GSTONEA2";
    stone.editorName = "Gray stone";
    TileDef elev;
    elev.textureNorth = elev.textureSouth = "ELEV1_1";
    elev.textureEast = elev.textureWest = "ELEV1_2";
    SectorDef sec;
    sec.textureFloor = "#707070";
    sec.textureCeiling = "#383838";

    Map m = makeNewMap(20, 12, {stone, elev}, 0, sec);
    m.name = "Editor Sample";
    // Dividing wall at x=10 with a door at (10,5).
    for (int y = 0; y < m.height; ++y) m.cell(0, 10, y).tile = 0;
    int door = ensureTile(m, makeDoorTile(DoorKind::Normal, guessNorthSouth(m, 0, 10, 5)));
    m.cell(0, 10, 5).tile = door;
    m.triggers.push_back(makeDoorTrigger(DoorKind::Normal, guessNorthSouth(m, 0, 10, 5), 10, 5, 0));
    // Secret pushwall at (5,0)... put a closet behind the top wall instead:
    // pushwall on (4,1) leading into a 1-tile nook at (4,0) is out of bounds,
    // so carve a nook at (3..5, 1) walled off by a pushwall at (4,2).
    for (int x = 3; x <= 5; ++x) m.cell(0, x, 2).tile = 0;
    m.triggers.push_back(makePushwallTrigger(4, 2, 0));
    // Elevator switch on the east wall of room 2.
    m.cell(0, 19, 6).tile = 1;
    Trigger exitT = makeExitTrigger(false, 19, 6, 0);
    faceTriggerToOpenSides(m, exitT);
    m.triggers.push_back(exitT);

    Thing p;
    p.x = 2.5;
    p.y = 6.5;
    p.angle = 0;
    p.type = "$Player1Start";
    m.things.push_back(p);
    Thing g;
    g.x = 15.5;
    g.y = 6.5;
    g.angle = 180;
    g.type = "Guard";
    m.things.push_back(g);
    Thing ammo;
    ammo.x = 4.5;
    ammo.y = 1.5;
    ammo.type = "Clip";
    m.things.push_back(ammo);

    int zones = autoZones(m);
    std::printf("zones: %d\n", zones);
    for (auto &pr : validate(m, {})) std::printf("validate: %s\n", pr.message.c_str());

    Wad w;
    w.putMap("MAP01", write(m));
    w.save(argv[1]);
    std::printf("wrote %s\n", argv[1]);
    return 0;
}
