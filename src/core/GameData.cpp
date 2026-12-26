#include "core/GameData.h"
#include "core/CodePageText.h"
#include "core/PathText.h"
#include "core/TextEncoding.h"

// The table, as it's built once
static std::vector<SupportedGame> buildSupportedGames() {
    std::vector<SupportedGame> games;

    // Diablo
    {
        SupportedGame game;
        game.gameName = "Diablo";
        game.registryKey = "SOFTWARE\\Blizzard Entertainment\\Archives";
        game.registryValue = "DiabloInstall";
        game.iconName = "blizzard/Diablo";

        GameComponent comp;
        comp.componentName = "Diablo";
        comp.fileName = "Diablo.exe";
        comp.targetFileName = "Diablo.exe";
        // 1.09 starts itself again and ends, but 1.00 doesn't. With 0, every
        // copy is patched, which works for both.
        comp.shuntCount = 0;
        comp.iconName = "blizzard/Diablo";
        comp.extendedRedir = true;
        comp.flags = 0;
        comp.aliases = {"diablo", "diablo1", "d1"};
        game.components.push_back(comp);

        games.push_back(game);
    }

    // Diablo: Hellfire
    {
        SupportedGame game;
        game.gameName = "Diablo: Hellfire";
        game.registryKey = "SOFTWARE\\Sierra OnLine\\Setup\\HELLFIRE";
        game.registryValue = "Directory";
        game.iconName = "sierra/hellfire";

        GameComponent comp;
        comp.componentName = "Diablo: Hellfire";
        comp.fileName = "Hellfire.exe";
        comp.targetFileName = "Hellfire.exe";
        comp.shuntCount = 1;
        comp.iconName = "sierra/hellfire";
        comp.extendedRedir = true;
        comp.flags = 0;
        comp.aliases = {"hellfire", "d1x"};
        game.components.push_back(comp);

        games.push_back(game);
    }

    // Diablo II
    {
        SupportedGame game;
        game.gameName = "Diablo II";
        game.registryKey = "SOFTWARE\\Blizzard Entertainment\\Diablo II";
        game.registryValue = "InstallPath";
        game.iconName = "blizzard/Diablo2";

        GameComponent comp;
        comp.componentName = "Diablo II";
        comp.fileName = "Diablo II.exe";
        comp.targetFileName = "Game.exe";
        comp.shuntCount = 0;
        comp.iconName = "blizzard/Diablo2";
        comp.extendedRedir = false;
        comp.flags = 0;
        comp.aliases = {"diablo2", "d2"};
        game.components.push_back(comp);

        games.push_back(game);
    }

    // Starcraft
    {
        SupportedGame game;
        game.gameName = "Starcraft";
        game.registryKey = "SOFTWARE\\Blizzard Entertainment\\Starcraft";
        game.registryValue = "InstallPath";
        game.iconName = "blizzard/Starcraft";

        GameComponent comp1;
        comp1.componentName = "Starcraft";
        comp1.fileName = "Starcraft.exe";
        comp1.targetFileName = "Starcraft.exe";
        comp1.shuntCount = 0;
        comp1.iconName = "blizzard/Starcraft";
        comp1.extendedRedir = true;
        comp1.flags = 0;
        comp1.aliases = {"starcraft", "sc", "starcraft1", "sc1"};
        game.components.push_back(comp1);

        GameComponent comp2;
        comp2.componentName = "Campaign Editor";
        comp2.fileName = "StarEdit.exe";
        comp2.targetFileName = "StarEdit.exe";
        comp2.shuntCount = 0;
        comp2.iconName = "blizzard/StarEdit";
        comp2.extendedRedir = true;
        comp2.flags = 0;
        comp2.aliases = {"staredit"};
        game.components.push_back(comp2);

        games.push_back(game);
    }

    // Warcraft II BNE
    {
        SupportedGame game;
        game.gameName = "Warcraft II BNE";
        game.registryKey = "SOFTWARE\\Blizzard Entertainment\\Warcraft II BNE";
        game.registryValue = "InstallPath";
        game.iconName = "blizzard/War2BNE";

        GameComponent comp;
        comp.componentName = "Warcraft II BNE";
        comp.fileName = "Warcraft II BNE.exe";
        comp.targetFileName = "Warcraft II BNE.exe";
        comp.shuntCount = 0;
        comp.iconName = "blizzard/War2BNE";
        comp.extendedRedir = true;
        comp.flags = 0;
        comp.aliases = {"warcraft2", "war2", "war2bne", "wc2", "wc2bne", "bne"};
        game.components.push_back(comp);

        games.push_back(game);
    }

    // Warcraft III
    {
        SupportedGame game;
        game.gameName = "Warcraft III";
        game.registryKey = "SOFTWARE\\Blizzard Entertainment\\Warcraft III";
        game.registryValue = "InstallPath";
        game.iconName = "blizzard/War3Head";

        GameComponent comp1;
        comp1.componentName = "Reign of Chaos";
        comp1.fileName = "Warcraft III.exe";
        comp1.targetFileName = "War3.exe";
        comp1.shuntCount = 0;
        comp1.iconName = "blizzard/War3";
        comp1.extendedRedir = true;
        comp1.flags = 0;
        comp1.aliases = {"warcraft3", "war3", "wc3", "war3roc", "wc3roc", "roc"};
        game.components.push_back(comp1);

        GameComponent comp2;
        comp2.componentName = "The Frozen Throne";
        comp2.fileName = "Frozen Throne.exe";
        comp2.targetFileName = "War3.exe";
        comp2.shuntCount = 0;
        comp2.iconName = "blizzard/War3x";
        comp2.extendedRedir = true;
        comp2.flags = 0;
        comp2.aliases = {"frozenthrone", "war3tft", "wc3tft", "war3x", "wc3x", "tft"};
        game.components.push_back(comp2);

        GameComponent comp3;
        comp3.componentName = "World Editor";
        comp3.fileName = "World Editor.exe";
        comp3.targetFileName = "WorldEdit.exe";
        comp3.shuntCount = 0;
        comp3.iconName = "blizzard/War3Edit";
        comp3.extendedRedir = true;
        comp3.flags = 0;
        comp3.aliases = {"worldeditor", "worldedit"};
        game.components.push_back(comp3);

        games.push_back(game);
    }

    // Lords of Magic SE
    {
        SupportedGame game;
        game.gameName = "Lords of Magic SE";
        game.registryKey = "SOFTWARE\\Sierra OnLine\\Setup\\LOMSE";
        game.registryValue = "Directory";
        game.iconName = "sierra/lomse";

        GameComponent comp;
        comp.componentName = "Lords of Magic SE";
        comp.fileName = "LOMSE.exe";
        comp.targetFileName = "LOMSE.exe";
        comp.shuntCount = 0;
        // Without these, it starts DPStub.exe, which starts it again with them,
        // and ends. Both use ShellExecuteEx, which MPQDraft can't follow.
        comp.parameters = "/*";
        comp.iconName = "sierra/lomse";
        comp.extendedRedir = true;
        comp.flags = 0;
        comp.aliases = {"lordsofmagic", "lordsofmagicse", "lomse"};
        game.components.push_back(comp);

        games.push_back(game);
    }

    return games;
}

const std::vector<SupportedGame>& getSupportedGames() {
    static const std::vector<SupportedGame> games = buildSupportedGames();
    return games;
}

bool defaultExtendedRedir(const GameComponent* component) {
    return component ? component->extendedRedir : false;
}

std::string gameForProgram(const std::string& path) {
    // More than one game has this program
    const std::vector<std::string> games = gamesForProgram(path);
    return games.size() == 1 ? games[0] : std::string();
}

std::vector<std::string> gamesForProgram(const std::string& path) {
    const std::string fileName = fileNameOf(path, 0);
    if (fileName.empty()) {
        return {};
    }

    std::vector<std::string> found;
    for (const SupportedGame& game : getSupportedGames()) {
        for (const GameComponent& component : game.components) {
            if (equalsIgnoringCase(component.targetFileName.c_str(), fileName.c_str(), 0) && !component.aliases.empty()) {
                found.push_back(component.aliases[0]);
            }
        }
    }
    return found;
}

std::string parametersForProgram(const std::string& path, const std::string& given) {
    const std::string fileName = fileNameOf(path, 0);
    for (const SupportedGame& game : getSupportedGames()) {
        for (const GameComponent& component : game.components) {
            if (component.parameters.empty() || !equalsIgnoringCase(component.fileName.c_str(), fileName.c_str(), 0)) {
                continue;
            }
            if (given.empty()) {
                return component.parameters;
            }
            const size_t start = given.find_first_not_of(' ');
            if (start != std::string::npos && given.compare(start, component.parameters.size(), component.parameters) == 0) {
                return given;
            }
            return component.parameters + " " + given;
        }
    }
    return given;
}

bool findComponentByAlias(const std::string& alias, const SupportedGame*& game, const GameComponent*& component) {
    for (const SupportedGame& candidateGame : getSupportedGames()) {
        for (const GameComponent& candidate : candidateGame.components) {
            for (const std::string& candidateAlias : candidate.aliases) {
                if (equalsIgnoringCase(candidateAlias.c_str(), alias.c_str(), CODE_PAGE_UTF8)) {
                    game = &candidateGame;
                    component = &candidate;
                    return true;
                }
            }
        }
    }
    return false;
}

const SupportedGame* gameOf(const GameComponent* component) {
    for (const SupportedGame& game : getSupportedGames()) {
        for (const GameComponent& candidate : game.components) {
            if (&candidate == component) {
                return &game;
            }
        }
    }
    return nullptr;
}
