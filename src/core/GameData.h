#ifndef GAMEDATA_H
#define GAMEDATA_H

#include <string>
#include <vector>

// Structure for a game component (executable)
struct GameComponent {
    std::string componentName;      // Display name (e.g., "Starcraft", "Campaign Editor")
    std::string fileName;           // File to launch (e.g., "Starcraft.exe")
    std::string targetFileName;     // Patch target filename (e.g., "Starcraft.exe")
    int shuntCount;                 // Shunt count for patching
    std::string iconName;           // The icon's name, such as "blizzard/Starcraft", which the GUI has (see gamedata_qt.h)
    bool extendedRedir;             // MPQD_EXTENDED_REDIR flag
    unsigned int flags;             // Additional flags
    std::vector<std::string> aliases;  // Aliases for this component
};

// Structure for a supported game
struct SupportedGame {
    std::string gameName;           // Display name (e.g., "Starcraft")
    std::string registryKey;        // Registry key for install path
    std::string registryValue;      // Registry value name
    std::string iconName;           // The game's icon, named as a component's is
    std::vector<GameComponent> components;  // List of components
};

// The supported games, built once and never changed, so the references and
// pointers into them stay valid
const std::vector<SupportedGame>& getSupportedGames();

// The component the command line names by one of its aliases, in any case, and
// the game it's one of. False if there's none.
bool findComponentByAlias(const std::string& alias, const SupportedGame*& game, const GameComponent*& component);

// The game a component of getSupportedGames() is one of, or nullptr for any
// other, such as a copy
const SupportedGame* gameOf(const GameComponent* component);

// Whether extended redirection starts out on for a target. A supported game's
// component decides for itself; for anything else (nullptr) it starts out off.
bool defaultExtendedRedir(const GameComponent* component);

// The game a program is, by its file name, as the command line names the game
// (its first alias), such as "starcraft". Empty if no game's program has that
// name, or more than one does, as Warcraft III's two games share theirs.
std::string gameForProgram(const std::string& path);

// Every game a program may be, by its file name, each by its first alias, such
// as "warcraft3" and "frozenthrone" for War3.exe. Empty if it's no game's.
std::vector<std::string> gamesForProgram(const std::string& path);

#endif // GAMEDATA_H
