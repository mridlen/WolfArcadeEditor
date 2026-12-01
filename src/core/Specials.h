// Specials.h - trigger actions from WolfArcade/src/lnspecials.h, with
// argument labels taken from the implementations in lnspec.cpp.
#pragma once

#include <array>
#include <string>
#include <vector>

namespace uwmf {

struct SpecialInfo {
    const char *name;
    int number;
    int argc;
    std::array<const char *, 5> argNames;
    const char *help;
};

const std::vector<SpecialInfo> &specials();
const SpecialInfo *findSpecial(const std::string &name); // case-insensitive

} // namespace uwmf
