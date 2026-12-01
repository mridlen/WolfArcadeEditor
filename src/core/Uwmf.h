// Uwmf.h - TEXTMAP reader and writer.
#pragma once

#include "Map.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace uwmf {

struct ParseError : std::runtime_error {
    int line;
    ParseError(int line, const std::string &msg)
        : std::runtime_error("line " + std::to_string(line) + ": " + msg), line(line) {}
};

struct ParseResult {
    Map map;
    // Things the editor accepted but WolfArcade would warn about or reject,
    // e.g. an int where the engine requires a float literal.
    std::vector<std::string> warnings;
};

// Parse TEXTMAP text.  Throws ParseError on syntax the engine can't read at
// all.  Recoverable deviations from what the engine accepts become warnings.
ParseResult parse(const std::string &text);

// Serialize in the recommended order (see UWMF-reference.md section 8).
// Output is locale-independent ASCII.
std::string write(const Map &map);

// Locale-independent float formatting that always has a decimal point.
std::string formatFloat(double v);

} // namespace uwmf
