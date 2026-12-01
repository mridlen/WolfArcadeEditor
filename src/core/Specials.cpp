#include "Specials.h"

#include <cctype>

namespace uwmf {

const std::vector<SpecialInfo> &specials()
{
    static const std::vector<SpecialInfo> list = {
        {"Door_Open", 1, 5, {"Tag (0 = this tile)", "Speed", "Open tics (-1 = stay open)", "Lock (key #)", "Type (bit0: 1 = N/S passage)"},
         "Opens a door tile. Classic door: speed 16, 300 tics."},
        {"Pushwall_Move", 2, 4, {"Tag (0 = this tile)", "Speed", "Direction (bits)", "Distance (tiles)", nullptr},
         "Pushes a wall. Classic: speed 8, direction 2, distance 2. Direction: bit 3 = absolute, bits 1-2 = side."},
        {"Exit_Normal", 3, 1, {"Unused", nullptr, nullptr, nullptr, nullptr}, "Ends the level (elevator switch)."},
        {"Exit_Secret", 4, 1, {"Unused", nullptr, nullptr, nullptr, nullptr}, "Ends the level, going to the secret level."},
        {"Teleport_NewMap", 5, 3, {"Map number", "Unused", "Flags", nullptr, nullptr}, "Changes to another map."},
        {"Exit_VictorySpin", 6, 0, {nullptr, nullptr, nullptr, nullptr, nullptr}, "Victory exit with the BJ spin."},
        {"Exit_Victory", 7, 1, {"Unused", nullptr, nullptr, nullptr, nullptr}, "Ends the episode."},
        {"Trigger_Execute", 8, 3, {"X", "Y", "Z", nullptr, nullptr}, "Runs the trigger(s) on another tile."},
        {"StartConversation", 9, 2, {"Actor tid", "Face talker (1)", nullptr, nullptr, nullptr}, "Starts a dialog."},
        {"Door_Elevator", 10, 5, {"Switch tag", "Speed", "Open tics", "Lock (key #)", "Type"}, "Elevator door."},
        {"Elevator_SwitchFloor", 11, 3, {"Elevator tag", "Door tag", "Call speed", "Next switch tag", nullptr},
         "Calls/sends an elevator."},
        {"Pushwall_MoveNoStop", 12, 4, {"Tag (0 = this tile)", "Speed", "Direction (bits)", "Distance (tiles)", nullptr},
         "Pushwall that keeps moving until blocked."},
        {"Teleport_Relative", 13, 3, {"Destination tag", "Angle (byte)", "Flags", nullptr, nullptr}, "Teleports the activator to a tagged tile."},
    };
    return list;
}

const SpecialInfo *findSpecial(const std::string &name)
{
    for (const SpecialInfo &s : specials()) {
        std::string n = s.name;
        if (n.size() != name.size()) continue;
        bool eq = true;
        for (size_t i = 0; i < n.size() && eq; ++i)
            eq = std::tolower((unsigned char)n[i]) == std::tolower((unsigned char)name[i]);
        if (eq) return &s;
    }
    return nullptr;
}

} // namespace uwmf
