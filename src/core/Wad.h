// Wad.h - minimal WAD reader/writer for UWMF map lumps.
#pragma once

#include <string>
#include <vector>

namespace uwmf {

struct Lump {
    std::string name; // up to 8 chars, upper case
    std::string data;
};

struct Wad {
    bool iwad = false;
    std::vector<Lump> lumps;

    // Throws std::runtime_error.
    static Wad load(const std::string &path);
    void save(const std::string &path) const; // writes atomically (temp + rename)

    // Names of UWMF maps: a marker lump directly followed by TEXTMAP.
    std::vector<std::string> mapNames() const;
    // TEXTMAP text for a map, or throws.
    std::string textmap(const std::string &mapName) const;
    // Insert or replace MAPNAME/TEXTMAP/ENDMAP.  Other lumps are untouched.
    void putMap(const std::string &mapName, const std::string &textmap);
    void removeMap(const std::string &mapName);

private:
    int findMap(const std::string &mapName) const; // index of marker or -1
};

std::string normalizeLumpName(const std::string &s);

} // namespace uwmf
