#include "Wad.h"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace uwmf {

namespace {
uint32_t rd32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
void wr32(std::string &s, uint32_t v)
{
    for (int i = 0; i < 4; ++i) s += char((v >> (8 * i)) & 0xFF);
}
bool ieqName(const std::string &a, const std::string &b) { return normalizeLumpName(a) == normalizeLumpName(b); }
} // namespace

std::string normalizeLumpName(const std::string &s)
{
    std::string r;
    for (char c : s) {
        if (c == 0) break;
        r += char(std::toupper((unsigned char)c));
        if (r.size() == 8) break;
    }
    return r;
}

Wad Wad::load(const std::string &path)
{
    std::ifstream f(std::filesystem::path(path), std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (all.size() < 12) throw std::runtime_error("not a WAD file (too small)");
    const unsigned char *d = reinterpret_cast<const unsigned char *>(all.data());
    std::string magic(all.data(), 4);
    if (magic != "PWAD" && magic != "IWAD") throw std::runtime_error("not a WAD file (bad header)");
    Wad w;
    w.iwad = magic == "IWAD";
    uint32_t count = rd32(d + 4), dirOfs = rd32(d + 8);
    if (dirOfs > all.size() || uint64_t(count) * 16 > all.size() - dirOfs)
        throw std::runtime_error("corrupt WAD directory");
    for (uint32_t i = 0; i < count; ++i) {
        const unsigned char *e = d + dirOfs + i * 16;
        uint32_t ofs = rd32(e), size = rd32(e + 4);
        if (size && (ofs > all.size() || size > all.size() - ofs))
            throw std::runtime_error("corrupt WAD lump entry");
        Lump l;
        l.name = normalizeLumpName(std::string(reinterpret_cast<const char *>(e + 8), 8));
        if (size) l.data = all.substr(ofs, size);
        w.lumps.push_back(std::move(l));
    }
    return w;
}

void Wad::save(const std::string &path) const
{
    std::string out = iwad ? "IWAD" : "PWAD";
    wr32(out, uint32_t(lumps.size()));
    wr32(out, 0); // patched below
    std::vector<uint32_t> ofs;
    for (const Lump &l : lumps) {
        ofs.push_back(uint32_t(out.size()));
        out += l.data;
    }
    uint32_t dir = uint32_t(out.size());
    for (size_t i = 0; i < lumps.size(); ++i) {
        wr32(out, lumps[i].data.empty() ? 0 : ofs[i]);
        wr32(out, uint32_t(lumps[i].data.size()));
        std::string n = normalizeLumpName(lumps[i].name);
        n.resize(8, '\0');
        out += n;
    }
    out[8] = char(dir & 0xFF);
    out[9] = char((dir >> 8) & 0xFF);
    out[10] = char((dir >> 16) & 0xFF);
    out[11] = char((dir >> 24) & 0xFF);

    std::filesystem::path p(path);
    std::filesystem::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) throw std::runtime_error("cannot write " + tmp.string());
        f.write(out.data(), std::streamsize(out.size()));
        if (!f) throw std::runtime_error("write failed for " + tmp.string());
    }
    std::error_code ec;
    std::filesystem::rename(tmp, p, ec);
    if (ec) {
        // Windows can refuse to rename over an existing file.
        std::filesystem::remove(p, ec);
        std::filesystem::rename(tmp, p, ec);
        if (ec) throw std::runtime_error("cannot replace " + path + ": " + ec.message());
    }
}

std::vector<std::string> Wad::mapNames() const
{
    std::vector<std::string> r;
    for (size_t i = 0; i + 1 < lumps.size(); ++i)
        if (lumps[i + 1].name == "TEXTMAP") r.push_back(lumps[i].name);
    return r;
}

int Wad::findMap(const std::string &mapName) const
{
    for (size_t i = 0; i + 1 < lumps.size(); ++i)
        if (ieqName(lumps[i].name, mapName) && lumps[i + 1].name == "TEXTMAP") return int(i);
    return -1;
}

std::string Wad::textmap(const std::string &mapName) const
{
    int i = findMap(mapName);
    if (i < 0) throw std::runtime_error("map " + mapName + " not found in WAD");
    return lumps[i + 1].data;
}

void Wad::removeMap(const std::string &mapName)
{
    int i = findMap(mapName);
    if (i < 0) return;
    size_t end = size_t(i) + 2;
    // UDMF-style maps may carry extra lumps between TEXTMAP and ENDMAP.
    for (size_t j = end; j < lumps.size() && j < size_t(i) + 16; ++j) {
        if (lumps[j].name == "ENDMAP") { end = j + 1; break; }
        if (lumps[j].name == "TEXTMAP") break; // next map; ours had no ENDMAP
    }
    lumps.erase(lumps.begin() + i, lumps.begin() + end);
}

void Wad::putMap(const std::string &mapName, const std::string &text)
{
    std::string name = normalizeLumpName(mapName);
    int i = findMap(name);
    size_t at = lumps.size();
    if (i >= 0) {
        at = size_t(i);
        removeMap(name);
    }
    std::vector<Lump> add{{name, {}}, {"TEXTMAP", text}, {"ENDMAP", {}}};
    lumps.insert(lumps.begin() + at, add.begin(), add.end());
}

} // namespace uwmf
