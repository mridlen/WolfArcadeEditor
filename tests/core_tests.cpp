// Format tests: parse/write round trips and engine-rule checks.
#include "Map.h"
#include "Tools.h"
#include "Uwmf.h"
#include "Wad.h"

#include <clocale>
#include <cstdio>
#include <filesystem>
#include <iostream>

static int failures = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (!(cond)) {                                                              \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; \
            ++failures;                                                             \
        }                                                                           \
    } while (0)

static const char *kExample = R"(namespace = "Wolf3D";
name = "Test Room";
tilesize = 64;
width = 3;
height = 3;

tile
{
	texturenorth = "GRAYSTONE1";
	texturesouth = "GRAYSTONE1";
	textureeast = "GRAYSTONE2";
	texturewest = "GRAYSTONE2";
}

sector
{
	texturefloor = "#717171";
	textureceiling = "#383838";
}

zone { }

plane { depth = 64; }

planemap
{
	{0, 0, -1}, {0, 0, -1}, {0, 0, -1},
	{0, 0, -1}, {-1, 0, 0, 258}, {0, 0, -1},
	{0, 0, -1}, {0, 0, -1}, {0, 0, -1}
}

thing
{
	x = 1.5;
	y = 1.5;
	z = 0.0;
	angle = 90;
	type = "$Player1Start";
	skill1 = true;
	skill2 = true;
	skill3 = true;
	skill4 = true;
}

trigger
{
	x = 1; y = 1; z = 0;
	action = "Door_Open";
	arg0 = 258; arg2 = -1;
	playercross = true;
	activatenorth = false;
}

editorstuff { foo = 1; }
)";

int main()
{
    // Simulate a comma-decimal locale: output must stay invariant.
    std::setlocale(LC_ALL, "de_DE.UTF-8");

    // Parse the reference example.
    uwmf::ParseResult r = uwmf::parse(kExample);
    const uwmf::Map &m = r.map;
    CHECK(m.width == 3 && m.height == 3);
    CHECK(m.tiles.size() == 1 && m.tiles[0].textureEast == "GRAYSTONE2");
    CHECK(m.sectors.size() == 1 && m.zones.size() == 1 && m.planes.size() == 1);
    CHECK(m.cell(0, 1, 1).tile == -1 && m.cell(0, 1, 1).zone == 0 && m.cell(0, 1, 1).tag == 258);
    CHECK(m.things.size() == 1 && m.things[0].x == 1.5 && m.things[0].type == "$Player1Start");
    CHECK(m.triggers.size() == 1 && m.triggers[0].arg[0] == 258 && m.triggers[0].arg[2] == -1);
    CHECK(m.triggers[0].playerCross && !m.triggers[0].activateNorth && m.triggers[0].activateSouth);
    CHECK(m.unknownBlocks.size() == 1);

    // Round trip.
    std::string text = uwmf::write(m);
    CHECK(text.find(',') != std::string::npos);
    CHECK(text.find("x = 1.5;") != std::string::npos);
    CHECK(text.find("z = 0.0;") != std::string::npos);
    CHECK(text.find("playercross = true;") != std::string::npos);
    uwmf::ParseResult r2 = uwmf::parse(text);
    CHECK(r2.map == m);
    CHECK(uwmf::write(r2.map) == text);

    // Float formatting.
    CHECK(uwmf::formatFloat(29) == "29.0");
    CHECK(uwmf::formatFloat(29.5) == "29.5");
    CHECK(uwmf::formatFloat(1234.25) == "1234.25");
    CHECK(uwmf::formatFloat(-0.125) == "-0.125");

    // Engine rules: too few cells is an error; int for float is a warning.
    bool threw = false;
    try {
        uwmf::parse("namespace=\"Wolf3D\";width=2;height=2;plane{depth=64;}planemap{{-1,0,0},{-1,0,0}}");
    } catch (const uwmf::ParseError &) {
        threw = true;
    }
    CHECK(threw);
    threw = false;
    try {
        uwmf::parse("namespace=\"Wolf3D\";width=1;height=1;plane{depth=64;}planemap{{-1,0,0},{-1,0,0}}");
    } catch (const uwmf::ParseError &) {
        threw = true;
    }
    CHECK(threw);
    {
        auto w = uwmf::parse("namespace=\"Wolf3D\";width=1;height=1;plane{depth=64;}planemap{{-1,0,0}}"
                             "thing{x=0;y=0;type=\"Guard\";}trigger{cross=true;}");
        CHECK(w.warnings.size() == 2); // eced "cross" key + out-of-range sector, no float warning
        CHECK(w.map.triggers[0].playerCross);
        CHECK(!w.map.things[0].skill[0]); // engine default: no skills
    }
    // width after planemap is an error.
    threw = false;
    try {
        uwmf::parse("width=1;height=1;plane{depth=64;}planemap{{-1,0,0}}width=2;");
    } catch (const uwmf::ParseError &) {
        threw = true;
    }
    CHECK(threw);

    // Palette maintenance keeps references consistent.
    {
        uwmf::Map p = uwmf::makeNewMap(8, 8, {}, 0, {});
        uwmf::TileDef t2;
        t2.textureNorth = "X";
        p.tiles.push_back(t2);
        p.cell(0, 3, 3).tile = 1;
        p.removeTile(0);
        CHECK(p.cell(0, 3, 3).tile == 0);
        CHECK(p.cell(0, 0, 0).tile == -1);
        p.tiles.push_back({});
        p.moveTile(0, 1);
        CHECK(p.cell(0, 3, 3).tile == 1);
    }

    // Auto-zones split at doors.
    {
        uwmf::Map z = uwmf::makeNewMap(7, 3, {}, 0, {});
        // Wall in the middle column with a door at (3,1).
        z.cell(0, 3, 0).tile = 0;
        z.cell(0, 3, 2).tile = 0;
        int door = uwmf::ensureTile(z, uwmf::makeDoorTile(uwmf::DoorKind::Normal, false));
        z.cell(0, 3, 1).tile = door;
        z.triggers.push_back(uwmf::makeDoorTrigger(uwmf::DoorKind::Normal, false, 3, 1, 0));
        CHECK(!uwmf::guessNorthSouth(z, 0, 3, 1));
        int n = uwmf::autoZones(z);
        CHECK(n == 2);
        CHECK(z.cell(0, 1, 1).zone != z.cell(0, 5, 1).zone);
        CHECK(z.cell(0, 3, 1).zone == -1);
        z.things.push_back({});
        z.things[0].x = 1.5;
        z.things[0].y = 1.5;
        z.things[0].type = "$Player1Start";
        auto probs = uwmf::validate(z, {});
        for (auto &pr : probs) std::cerr << "  validate: " << pr.message << "\n";
        CHECK(probs.empty());
    }

    // WAD round trip.
    {
        auto path = std::filesystem::temp_directory_path() / "uwmf_test.wad";
        uwmf::Wad w;
        w.lumps.push_back({"README", "hello"});
        w.putMap("map01", text);
        w.putMap("MAP02", "x");
        w.putMap("MAP01", text); // replace in place
        w.save(path.string());
        uwmf::Wad w2 = uwmf::Wad::load(path.string());
        CHECK(w2.lumps.size() == 7);
        CHECK(w2.lumps[1].name == "MAP01");
        CHECK(w2.mapNames().size() == 2);
        CHECK(w2.textmap("map01") == text);
        std::filesystem::remove(path);
    }

    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "all core tests passed\n";
    return 0;
}
