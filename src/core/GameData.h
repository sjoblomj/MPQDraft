#ifndef GAMEDATA_H
#define GAMEDATA_H

#include <string>
#include <vector>

struct GameComponent {
    std::string componentName;
    std::string fileName;           // Such as "Starcraft.exe"
    std::string targetFileName;     // The program to patch, which the one started may start
    int shuntCount;
    std::string iconName;           // Such as "blizzard/Starcraft", which the GUI has (see gamedata_qt.h)
    bool extendedRedir;             // MPQD_EXTENDED_REDIR
    unsigned int flags;
    std::string parameters;         // What it always has to be started with, before the user's own, or empty
    std::vector<std::string> aliases;
};

// Structure for a supported game
struct SupportedGame {
    std::string gameName;
    std::string registryKey;
    std::string registryValue;
    std::string iconName;           // The game's icon, named as a component's is
    std::vector<GameComponent> components;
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

// What to start a program with: the given parameters, after those its game
// always needs (see GameComponent::parameters), unless they start with them
// already. The program is known by its file name.
std::string parametersForProgram(const std::string& path, const std::string& given);

#endif // GAMEDATA_H
