// Tools.h - higher-level map operations: zones, doors, validation.
#pragma once

#include "Map.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace uwmf {

// Recompute sound zones: each connected area of open floor, split at doors,
// gets its own zone.  Door cells and walls get no zone; pushwall cells take an
// adjacent zone.  Rewrites the zone palette.  Returns the zone count.
int autoZones(Map &m, int plane = 0);

// Is this cell a door (door-style tile, or targeted by a door trigger)?
bool isDoorCell(const Map &m, int plane, int x, int y);
// The same for every cell at once (row-major).
std::vector<bool> doorCells(const Map &m, int plane);

// Classic door definitions (from xlat/wolf3d.txt).  `northSouth` = passage runs
// north-south (door slides in an E/W wall line).
enum class DoorKind { Normal, GoldKey, SilverKey, Elevator };
TileDef makeDoorTile(DoorKind kind, bool northSouth);
Trigger makeDoorTrigger(DoorKind kind, bool northSouth, int x, int y, int z);
Trigger makePushwallTrigger(int x, int y, int z);
Trigger makeExitTrigger(bool secret, int x, int y, int z);

// Guess the passage direction at (x,y) from its neighbours.
bool guessNorthSouth(const Map &m, int plane, int x, int y);
// Set the activate* flags to the faces that border open floor.
void faceTriggerToOpenSides(const Map &m, Trigger &t);

// Index of a palette tile equal to `t` (ignoring editorName), or -1.
int findTile(const Map &m, const TileDef &t);
// Find or append; returns the index.
int ensureTile(Map &m, const TileDef &t);

struct Problem {
    enum Severity { Error, Warning, Info } severity;
    std::string message;
    int x = -1, y = -1; // tile to jump to, if any
};

struct ValidationContext {
    // Optional knowledge from game data; empty sets disable those checks.
    std::set<std::string> knownThingTypes;  // lower-case
    std::set<std::string> knownTextures;    // upper-case
};

std::vector<Problem> validate(const Map &m, const ValidationContext &ctx);

std::string lower(std::string s);
std::string upper(std::string s);

} // namespace uwmf
