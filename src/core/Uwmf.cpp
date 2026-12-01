#include "Uwmf.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <functional>

namespace uwmf {

// ---------------------------------------------------------------------------
// Lexer
// ---------------------------------------------------------------------------
namespace {

enum class Tok { End, Ident, Int, Float, String, Bool, Punct };

struct Token {
    Tok type = Tok::End;
    std::string str; // identifier / string contents / punct char
    long long i = 0;
    double f = 0;
    bool b = false;
    int line = 1;
    size_t begin = 0, end = 0; // source offsets
};

bool ieq(const std::string &a, const char *b)
{
    size_t n = std::char_traits<char>::length(b);
    if (a.size() != n) return false;
    for (size_t k = 0; k < n; ++k)
        if (std::tolower((unsigned char)a[k]) != std::tolower((unsigned char)b[k])) return false;
    return true;
}

class Lexer {
public:
    explicit Lexer(const std::string &s) : src(s) {}

    Token next()
    {
        skipSpace();
        Token t;
        t.line = line;
        t.begin = pos;
        if (pos >= src.size()) { t.type = Tok::End; t.end = pos; return t; }
        char c = src[pos];
        if (std::isalpha((unsigned char)c) || c == '_') {
            size_t s = pos;
            while (pos < src.size() && (std::isalnum((unsigned char)src[pos]) || src[pos] == '_')) ++pos;
            t.str = src.substr(s, pos - s);
            if (ieq(t.str, "true") || ieq(t.str, "false")) {
                t.type = Tok::Bool;
                t.b = ieq(t.str, "true");
            } else
                t.type = Tok::Ident;
        } else if (std::isdigit((unsigned char)c) ||
                   (c == '.' && pos + 1 < src.size() && std::isdigit((unsigned char)src[pos + 1]))) {
            size_t s = pos;
            bool isFloat = false;
            if (c == '0' && pos + 1 < src.size() && (src[pos + 1] == 'x' || src[pos + 1] == 'X')) {
                pos += 2;
                while (pos < src.size() && std::isxdigit((unsigned char)src[pos])) ++pos;
                t.type = Tok::Int;
                t.i = std::strtoll(src.substr(s, pos - s).c_str(), nullptr, 16);
            } else {
                while (pos < src.size() && std::isdigit((unsigned char)src[pos])) ++pos;
                if (pos < src.size() && src[pos] == '.') {
                    isFloat = true;
                    ++pos;
                    while (pos < src.size() && std::isdigit((unsigned char)src[pos])) ++pos;
                }
                if (pos < src.size() && (src[pos] == 'e' || src[pos] == 'E')) {
                    size_t save = pos++;
                    if (pos < src.size() && (src[pos] == '+' || src[pos] == '-')) ++pos;
                    if (pos < src.size() && std::isdigit((unsigned char)src[pos])) {
                        isFloat = true;
                        while (pos < src.size() && std::isdigit((unsigned char)src[pos])) ++pos;
                    } else
                        pos = save;
                }
                std::string num = src.substr(s, pos - s);
                if (isFloat) {
                    t.type = Tok::Float;
                    t.f = parseDouble(num);
                } else {
                    t.type = Tok::Int;
                    t.i = std::strtoll(num.c_str(), nullptr, 10);
                }
            }
        } else if (c == '"') {
            ++pos;
            std::string out;
            while (true) {
                if (pos >= src.size()) throw ParseError(t.line, "unterminated string");
                char d = src[pos++];
                if (d == '"') break;
                if (d == '\n') ++line;
                if (d == '\\' && pos < src.size()) {
                    char e = src[pos++];
                    switch (e) {
                    case 'n': out += '\n'; break;
                    case 't': out += '\t'; break;
                    default: out += e; break;
                    }
                } else
                    out += d;
            }
            t.type = Tok::String;
            t.str = out;
        } else {
            ++pos;
            t.type = Tok::Punct;
            t.str = std::string(1, c);
        }
        t.end = pos;
        return t;
    }

    size_t position() const { return pos; }
    const std::string &source() const { return src; }

private:
    // Locale-independent double parse (strtod honors LC_NUMERIC).
    static double parseDouble(const std::string &s)
    {
        double intPart = 0, frac = 0, scale = 1;
        size_t i = 0;
        while (i < s.size() && std::isdigit((unsigned char)s[i])) intPart = intPart * 10 + (s[i++] - '0');
        if (i < s.size() && s[i] == '.') {
            ++i;
            while (i < s.size() && std::isdigit((unsigned char)s[i])) {
                scale /= 10;
                frac += (s[i++] - '0') * scale;
            }
        }
        double v = intPart + frac;
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
            ++i;
            int sign = 1, ex = 0;
            if (i < s.size() && (s[i] == '+' || s[i] == '-')) sign = s[i++] == '-' ? -1 : 1;
            while (i < s.size() && std::isdigit((unsigned char)s[i])) ex = ex * 10 + (s[i++] - '0');
            v *= std::pow(10.0, sign * ex);
        }
        return v;
    }

    void skipSpace()
    {
        while (pos < src.size()) {
            char c = src[pos];
            if (c == '\n') { ++line; ++pos; }
            else if (std::isspace((unsigned char)c)) ++pos;
            else if (c == '/' && pos + 1 < src.size() && src[pos + 1] == '/') {
                while (pos < src.size() && src[pos] != '\n') ++pos;
            } else if (c == '/' && pos + 1 < src.size() && src[pos + 1] == '*') {
                pos += 2;
                while (pos + 1 < src.size() && !(src[pos] == '*' && src[pos + 1] == '/')) {
                    if (src[pos] == '\n') ++line;
                    ++pos;
                }
                pos = std::min(src.size(), pos + 2);
            } else
                break;
        }
    }

    const std::string &src;
    size_t pos = 0;
    int line = 1;
};

// ---------------------------------------------------------------------------
// Parser
// ---------------------------------------------------------------------------
class Parser {
public:
    explicit Parser(const std::string &text) : lex(text) { advance(); }

    ParseResult run()
    {
        ParseResult r;
        Map &m = r.map;
        m.tiles.clear();
        m.sectors.clear();
        m.zones.clear();
        m.planes.clear();
        m.width = 64;
        m.height = 64;
        m.tileSize = 64;
        m.ns.clear();
        m.name.clear();
        bool headerLocked = false;
        bool sawNamespace = false;
        std::vector<std::vector<Cell>> planemaps;

        while (cur.type != Tok::End) {
            Token keyTok = expect(Tok::Ident, "identifier");
            std::string key = keyTok.str;
            if (isPunct('=')) {
                advance();
                if (ieq(key, "namespace")) {
                    m.ns = getString();
                    sawNamespace = true;
                    if (m.ns != "Wolf3D" && m.ns != "ECWolf-v12" && m.ns != "ECWolf-v14")
                        warn(keyTok.line, "namespace \"" + m.ns + "\" is not one WolfArcade supports");
                } else if (ieq(key, "name")) m.name = getString();
                else if (ieq(key, "tilesize")) m.tileSize = getInt(false);
                else if (ieq(key, "width") || ieq(key, "height")) {
                    if (headerLocked) throw ParseError(keyTok.line, "changing dimensions after a planemap");
                    int v = getInt(false);
                    if (v <= 0 || v > 4096) throw ParseError(keyTok.line, "bad map dimension");
                    (ieq(key, "width") ? m.width : m.height) = v;
                } else if (ieq(key, "defaultlightlevel")) m.defaultLightLevel = getInt(false);
                else if (ieq(key, "defaultvisibility")) m.defaultVisibility = getFloat(false);
                else if (ieq(key, "sky")) m.sky = getString();
                else if (ieq(key, "skyhorizonoffset")) m.skyHorizonOffset = getInt(true);
                else {
                    size_t b = keyTok.begin;
                    skipValue();
                    expectPunct(';');
                    m.unknownHeader.push_back({lex.source().substr(b, prevEnd - b)});
                    warn(keyTok.line, "unknown top-level key \"" + key + "\" kept as-is");
                    continue;
                }
                expectPunct(';');
            } else if (isPunct('{')) {
                advance();
                if (ieq(key, "planemap")) {
                    headerLocked = true;
                    planemaps.push_back(parsePlanemap(m.width * m.height));
                } else if (ieq(key, "tile")) m.tiles.push_back(parseTile());
                else if (ieq(key, "sector")) m.sectors.push_back(parseSector());
                else if (ieq(key, "zone")) { skipBlockBody("zone"); m.zones.push_back({}); }
                else if (ieq(key, "plane")) m.planes.push_back(parsePlane());
                else if (ieq(key, "thing")) m.things.push_back(parseThing());
                else if (ieq(key, "trigger")) m.triggers.push_back(parseTrigger());
                else {
                    size_t b = keyTok.begin;
                    int depth = 1;
                    while (depth > 0) {
                        if (cur.type == Tok::End) throw ParseError(cur.line, "unterminated block " + key);
                        if (isPunct('{')) ++depth;
                        if (isPunct('}')) --depth;
                        advance();
                    }
                    m.unknownBlocks.push_back({lex.source().substr(b, prevEnd - b)});
                    warn(keyTok.line, "unknown block \"" + key + "\" kept as-is");
                }
            } else
                throw ParseError(cur.line, "invalid syntax after \"" + key + "\"");
        }

        if (!sawNamespace) warn(1, "no namespace given; WolfArcade expects one");
        if (planemaps.size() > m.planes.size())
            throw ParseError(1, "more planemap blocks than plane blocks");
        for (size_t i = 0; i < m.planes.size(); ++i) {
            if (i < planemaps.size()) m.planes[i].cells = std::move(planemaps[i]);
            else {
                warn(1, "plane " + std::to_string(i) + " has no planemap; filled with empty cells");
                m.planes[i].cells.assign(size_t(m.width) * m.height, Cell{});
            }
        }
        if (m.planes.empty()) {
            warn(1, "map has no plane; one was added");
            Plane p;
            p.cells.assign(size_t(m.width) * m.height, Cell{});
            m.planes.push_back(p);
        }
        // Out-of-range indices load as "none" in the engine; mirror that.
        int bad = 0;
        for (Plane &p : m.planes)
            for (Cell &c : p.cells) {
                if (c.tile >= (int)m.tiles.size() || c.tile < -1) { c.tile = -1; ++bad; }
                if (c.sector >= (int)m.sectors.size() || c.sector < -1) { c.sector = -1; ++bad; }
                if (c.zone >= (int)m.zones.size() || c.zone < -1) { c.zone = -1; ++bad; }
            }
        if (bad) warn(1, std::to_string(bad) + " out-of-range planemap index(es) treated as none");
        if (m.ns.empty()) m.ns = "Wolf3D";
        r.warnings = std::move(warnings);
        return r;
    }

private:
    Lexer lex;
    Token cur;
    size_t prevEnd = 0;
    std::vector<std::string> warnings;

    void warn(int line, const std::string &s) { warnings.push_back("line " + std::to_string(line) + ": " + s); }

    void advance()
    {
        prevEnd = cur.end;
        cur = lex.next();
    }
    bool isPunct(char c) const { return cur.type == Tok::Punct && cur.str[0] == c; }
    Token expect(Tok t, const char *what)
    {
        if (cur.type != t) throw ParseError(cur.line, std::string("expected ") + what + describeCur());
        Token r = cur;
        advance();
        return r;
    }
    void expectPunct(char c)
    {
        if (!isPunct(c)) throw ParseError(cur.line, std::string("expected '") + c + "'" + describeCur());
        advance();
    }
    std::string describeCur() const
    {
        switch (cur.type) {
        case Tok::End: return " but reached end of file";
        case Tok::Ident: return " but found \"" + cur.str + "\"";
        case Tok::String: return " but found a string";
        case Tok::Int: return " but found " + std::to_string(cur.i);
        case Tok::Float: return " but found a float";
        case Tok::Bool: return " but found a bool";
        case Tok::Punct: return " but found '" + cur.str + "'";
        }
        return {};
    }

    std::string getString() { return expect(Tok::String, "a string").str; }
    bool getBool() { return expect(Tok::Bool, "true or false").b; }
    int getInt(bool allowNeg)
    {
        int line = cur.line;
        bool neg = false;
        if (isPunct('-')) { neg = true; advance(); }
        if (cur.type == Tok::Float) {
            warn(line, "float given where WolfArcade requires an integer");
            double f = cur.f;
            advance();
            return int(neg ? -f : f);
        }
        long long v = expect(Tok::Int, "an integer").i;
        if (neg && !allowNeg) warn(line, "negative value where WolfArcade expects an unsigned integer");
        return int(neg ? -v : v);
    }
    double getFloat(bool allowNeg)
    {
        int line = cur.line;
        bool neg = false;
        if (isPunct('-')) { neg = true; advance(); }
        double v;
        if (cur.type == Tok::Int) {
            // The engine's scanner accepts an int wherever a float is wanted.
            v = double(cur.i);
            advance();
        } else
            v = expect(Tok::Float, "a float").f;
        if (neg && !allowNeg) warn(line, "negative value where WolfArcade expects an unsigned float");
        return neg ? -v : v;
    }
    void skipValue()
    {
        if (isPunct('-')) advance();
        if (cur.type == Tok::End || cur.type == Tok::Punct)
            throw ParseError(cur.line, "expected a value" + describeCur());
        advance();
    }

    // Generic key=value block.  handler returns false for unknown keys.
    void parseBlock(const char *blockName, const std::function<bool(const std::string &)> &handler)
    {
        while (!isPunct('}')) {
            Token k = expect(Tok::Ident, "a key");
            expectPunct('=');
            if (!handler(k.str)) {
                warn(k.line, std::string("unknown key \"") + k.str + "\" in " + blockName + " ignored");
                skipValue();
            }
            expectPunct(';');
        }
        advance();
    }
    void skipBlockBody(const char *name)
    {
        parseBlock(name, [](const std::string &) { return false; });
    }

    std::vector<Cell> parsePlanemap(int size)
    {
        std::vector<Cell> cells;
        cells.reserve(size);
        int startLine = cur.line;
        while (!isPunct('}')) {
            expectPunct('{');
            Cell c;
            c.tile = getInt(true);
            expectPunct(',');
            c.sector = getInt(true);
            expectPunct(',');
            c.zone = getInt(true);
            if (isPunct(',')) {
                advance();
                c.tag = getInt(true);
            }
            expectPunct('}');
            cells.push_back(c);
            if ((int)cells.size() == size) {
                if (isPunct(','))
                    throw ParseError(cur.line, "planemap has more than width*height cells");
                break;
            }
            expectPunct(',');
        }
        if ((int)cells.size() != size)
            throw ParseError(startLine, "not enough data in planemap (" + std::to_string(cells.size()) + " of " +
                                            std::to_string(size) + " cells)");
        expectPunct('}');
        return cells;
    }

    TileDef parseTile()
    {
        TileDef t;
        parseBlock("tile", [&](const std::string &k) {
            if (ieq(k, "texturenorth")) t.textureNorth = getString();
            else if (ieq(k, "texturesouth")) t.textureSouth = getString();
            else if (ieq(k, "textureeast")) t.textureEast = getString();
            else if (ieq(k, "texturewest")) t.textureWest = getString();
            else if (ieq(k, "textureoverhead")) t.textureOverhead = getString();
            else if (ieq(k, "blockingnorth")) t.blockingNorth = getBool();
            else if (ieq(k, "blockingsouth")) t.blockingSouth = getBool();
            else if (ieq(k, "blockingeast")) t.blockingEast = getBool();
            else if (ieq(k, "blockingwest")) t.blockingWest = getBool();
            else if (ieq(k, "offsetvertical")) t.offsetVertical = getBool();
            else if (ieq(k, "offsethorizontal")) t.offsetHorizontal = getBool();
            else if (ieq(k, "dontoverlay")) t.dontOverlay = getBool();
            else if (ieq(k, "mapped")) t.mapped = getInt(false);
            else if (ieq(k, "soundsequence")) t.soundSequence = getString();
            else if (ieq(k, "editorname")) t.editorName = getString();
            else return false;
            return true;
        });
        return t;
    }

    SectorDef parseSector()
    {
        SectorDef s;
        s.textureFloor.clear();
        s.textureCeiling.clear();
        parseBlock("sector", [&](const std::string &k) {
            if (ieq(k, "texturefloor")) s.textureFloor = getString();
            else if (ieq(k, "textureceiling")) s.textureCeiling = getString();
            else if (ieq(k, "editorname")) s.editorName = getString();
            else if (ieq(k, "light")) { skipValue(); } // eced writes this; ECWolf ignores it
            else return false;
            return true;
        });
        return s;
    }

    Plane parsePlane()
    {
        Plane p;
        parseBlock("plane", [&](const std::string &k) {
            if (ieq(k, "depth")) p.depth = getInt(false);
            else return false;
            return true;
        });
        return p;
    }

    Thing parseThing()
    {
        Thing t;
        t.skill = {false, false, false, false}; // engine default
        parseBlock("thing", [&](const std::string &k) {
            if (ieq(k, "x")) t.x = getFloat(false);
            else if (ieq(k, "y")) t.y = getFloat(false);
            else if (ieq(k, "z")) t.z = getFloat(false);
            else if (ieq(k, "angle")) t.angle = getInt(false);
            else if (ieq(k, "type")) {
                if (cur.type == Tok::Int) {
                    warn(cur.line, "numeric thing type is deprecated; kept as a number");
                    t.type = std::to_string(cur.i);
                    advance();
                } else
                    t.type = getString();
            } else if (ieq(k, "ambush")) t.ambush = getBool();
            else if (ieq(k, "patrol")) t.patrol = getBool();
            else if (ieq(k, "skill1")) t.skill[0] = getBool();
            else if (ieq(k, "skill2")) t.skill[1] = getBool();
            else if (ieq(k, "skill3")) t.skill[2] = getBool();
            else if (ieq(k, "skill4")) t.skill[3] = getBool();
            else return false;
            return true;
        });
        return t;
    }

    Trigger parseTrigger()
    {
        Trigger t;
        parseBlock("trigger", [&](const std::string &k) {
            if (ieq(k, "x")) t.x = getInt(false);
            else if (ieq(k, "y")) t.y = getInt(false);
            else if (ieq(k, "z")) t.z = getInt(false);
            else if (ieq(k, "action")) {
                if (cur.type == Tok::Int) {
                    warn(cur.line, "numeric action is deprecated; kept as a number");
                    t.action = std::to_string(cur.i);
                    advance();
                } else
                    t.action = getString();
            } else if (k.size() == 4 && ieq(k.substr(0, 3), "arg") && k[3] >= '0' && k[3] <= '4')
                t.arg[k[3] - '0'] = getInt(true);
            else if (ieq(k, "activatenorth")) t.activateNorth = getBool();
            else if (ieq(k, "activatesouth")) t.activateSouth = getBool();
            else if (ieq(k, "activateeast")) t.activateEast = getBool();
            else if (ieq(k, "activatewest")) t.activateWest = getBool();
            else if (ieq(k, "playeruse")) t.playerUse = getBool();
            else if (ieq(k, "playercross")) t.playerCross = getBool();
            else if (ieq(k, "cross")) {
                warn(cur.line, "\"cross\" is not a WolfArcade key (eced bug); read as playercross");
                t.playerCross = getBool();
            } else if (ieq(k, "monsteruse")) t.monsterUse = getBool();
            else if (ieq(k, "repeatable")) t.repeatable = getBool();
            else if (ieq(k, "secret")) t.secret = getBool();
            else return false;
            return true;
        });
        return t;
    }
};

// ---------------------------------------------------------------------------
// Writer helpers
// ---------------------------------------------------------------------------
std::string quote(const std::string &s)
{
    std::string r = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') r += '\\';
        if (c == '\n') { r += "\\n"; continue; }
        r += c;
    }
    return r + "\"";
}

const char *b(bool v) { return v ? "true" : "false"; }

} // namespace

std::string formatFloat(double v)
{
    if (!std::isfinite(v)) v = 0;
    long long scaled = std::llround(v * 10000.0);
    bool neg = scaled < 0;
    unsigned long long a = neg ? (unsigned long long)(-scaled) : (unsigned long long)scaled;
    unsigned long long ip = a / 10000, fp = a % 10000;
    std::string frac = std::to_string(fp);
    frac = std::string(4 - frac.size(), '0') + frac;
    while (frac.size() > 1 && frac.back() == '0') frac.pop_back();
    return (neg ? "-" : "") + std::to_string(ip) + "." + frac;
}

ParseResult parse(const std::string &text)
{
    Parser p(text);
    return p.run();
}

std::string write(const Map &m)
{
    std::string o;
    o.reserve(size_t(m.width) * m.height * 16 + 4096);
    auto kv = [&](const char *indent, const char *k, const std::string &v) {
        o += indent;
        o += k;
        o += " = ";
        o += v;
        o += ";\n";
    };
    const char *I = "\t";

    kv("", "namespace", quote(m.requiredNamespace()));
    kv("", "name", quote(m.name));
    kv("", "tilesize", std::to_string(m.tileSize));
    kv("", "width", std::to_string(m.width));
    kv("", "height", std::to_string(m.height));
    if (m.defaultLightLevel) kv("", "defaultlightlevel", std::to_string(*m.defaultLightLevel));
    if (m.defaultVisibility) kv("", "defaultvisibility", formatFloat(*m.defaultVisibility));
    if (m.sky) kv("", "sky", quote(*m.sky));
    if (m.skyHorizonOffset) kv("", "skyhorizonoffset", std::to_string(*m.skyHorizonOffset));
    for (const UnknownEntry &u : m.unknownHeader) o += u.text + "\n";
    o += "\n";

    for (const TileDef &t : m.tiles) {
        o += "tile\n{\n";
        if (!t.textureNorth.empty()) kv(I, "texturenorth", quote(t.textureNorth));
        if (!t.textureSouth.empty()) kv(I, "texturesouth", quote(t.textureSouth));
        if (!t.textureEast.empty()) kv(I, "textureeast", quote(t.textureEast));
        if (!t.textureWest.empty()) kv(I, "texturewest", quote(t.textureWest));
        if (!t.textureOverhead.empty()) kv(I, "textureoverhead", quote(t.textureOverhead));
        if (!t.blockingNorth) kv(I, "blockingnorth", "false");
        if (!t.blockingSouth) kv(I, "blockingsouth", "false");
        if (!t.blockingEast) kv(I, "blockingeast", "false");
        if (!t.blockingWest) kv(I, "blockingwest", "false");
        if (t.offsetVertical) kv(I, "offsetvertical", "true");
        if (t.offsetHorizontal) kv(I, "offsethorizontal", "true");
        if (t.dontOverlay) kv(I, "dontoverlay", "true");
        if (t.mapped) kv(I, "mapped", std::to_string(std::max(0, t.mapped)));
        if (!t.soundSequence.empty()) kv(I, "soundsequence", quote(t.soundSequence));
        if (!t.editorName.empty()) kv(I, "editorname", quote(t.editorName));
        o += "}\n\n";
    }
    for (const SectorDef &s : m.sectors) {
        o += "sector\n{\n";
        if (!s.textureFloor.empty()) kv(I, "texturefloor", quote(s.textureFloor));
        if (!s.textureCeiling.empty()) kv(I, "textureceiling", quote(s.textureCeiling));
        if (!s.editorName.empty()) kv(I, "editorname", quote(s.editorName));
        o += "}\n\n";
    }
    for (size_t i = 0; i < m.zones.size(); ++i) o += "zone\n{\n}\n\n";
    for (const Plane &p : m.planes) {
        o += "plane\n{\n";
        kv(I, "depth", std::to_string(std::max(0, p.depth)));
        o += "}\n\n";
    }
    for (const Plane &p : m.planes) {
        o += "planemap\n{\n";
        for (int y = 0; y < m.height; ++y) {
            o += "\t";
            for (int x = 0; x < m.width; ++x) {
                const Cell &c = p.cells[size_t(y) * m.width + x];
                o += '{';
                o += std::to_string(c.tile);
                o += ',';
                o += std::to_string(c.sector);
                o += ',';
                o += std::to_string(c.zone);
                if (c.tag != 0) {
                    o += ',';
                    o += std::to_string(c.tag);
                }
                o += '}';
                bool last = (y == m.height - 1 && x == m.width - 1);
                if (!last) o += (x == m.width - 1) ? "," : ", ";
            }
            o += "\n";
        }
        o += "}\n\n";
    }
    for (const Thing &t : m.things) {
        o += "thing\n{\n";
        kv(I, "x", formatFloat(std::max(0.0, t.x)));
        kv(I, "y", formatFloat(std::max(0.0, t.y)));
        kv(I, "z", formatFloat(std::max(0.0, t.z)));
        kv(I, "angle", std::to_string(((t.angle % 360) + 360) % 360));
        bool numeric = !t.type.empty() && std::all_of(t.type.begin(), t.type.end(), ::isdigit);
        kv(I, "type", numeric ? t.type : quote(t.type));
        if (t.ambush) kv(I, "ambush", "true");
        if (t.patrol) kv(I, "patrol", "true");
        kv(I, "skill1", b(t.skill[0]));
        kv(I, "skill2", b(t.skill[1]));
        kv(I, "skill3", b(t.skill[2]));
        kv(I, "skill4", b(t.skill[3]));
        o += "}\n\n";
    }
    for (const Trigger &t : m.triggers) {
        o += "trigger\n{\n";
        kv(I, "x", std::to_string(std::max(0, t.x)));
        kv(I, "y", std::to_string(std::max(0, t.y)));
        kv(I, "z", std::to_string(std::max(0, t.z)));
        bool numeric = !t.action.empty() && std::all_of(t.action.begin(), t.action.end(), ::isdigit);
        kv(I, "action", numeric ? t.action : quote(t.action));
        for (int i = 0; i < 5; ++i)
            if (t.arg[i]) {
                char key[5] = {'a', 'r', 'g', char('0' + i), 0};
                kv(I, key, std::to_string(t.arg[i]));
            }
        if (!t.activateNorth) kv(I, "activatenorth", "false");
        if (!t.activateSouth) kv(I, "activatesouth", "false");
        if (!t.activateEast) kv(I, "activateeast", "false");
        if (!t.activateWest) kv(I, "activatewest", "false");
        if (t.playerUse) kv(I, "playeruse", "true");
        if (t.playerCross) kv(I, "playercross", "true");
        if (t.monsterUse) kv(I, "monsteruse", "true");
        if (t.repeatable) kv(I, "repeatable", "true");
        if (t.secret) kv(I, "secret", "true");
        o += "}\n\n";
    }
    for (const UnknownEntry &u : m.unknownBlocks) o += u.text + "\n\n";
    return o;
}

} // namespace uwmf
