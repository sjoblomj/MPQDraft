#ifndef GAMEDATA_QT_H
#define GAMEDATA_QT_H

#include "core/GameData.h"
#include "core/GameDetection.h"
#include <QString>

// gamedata_qt.h : The game table's texts as Qt's strings, and its icons

inline QString getComponentName(const GameComponent& comp) {
    return QString::fromStdString(comp.componentName);
}

inline QString getFileName(const GameComponent& comp) {
    return QString::fromStdString(comp.fileName);
}

inline QString getTargetFileName(const GameComponent& comp) {
    return QString::fromStdString(comp.targetFileName);
}

// Where the GUI keeps the icon the game table names
inline QString gameIconPath(const std::string& iconName) {
    return iconName.empty() ? QString() : ":/icons/" + QString::fromStdString(iconName) + ".ico";
}

inline QString getIconPath(const GameComponent& comp) {
    return gameIconPath(comp.iconName);
}

// A remembered application's icon: its own, or else its game's
inline QString applicationIconPath(const ApplicationData& app) {
    return app.iconPath.empty() ? gameIconPath(app.iconName) : QString::fromStdString(app.iconPath);
}

inline QString getGameName(const SupportedGame& game) {
    return QString::fromStdString(game.gameName);
}

// A game's component as the GUI names it: "Game - Component", or the game's
// name alone for a game of one component
inline QString componentDisplayName(const SupportedGame& game, const GameComponent& component) {
    return game.components.size() == 1 ? getGameName(game) : getGameName(game) + " - " + getComponentName(component);
}

inline QString getRegistryKey(const SupportedGame& game) {
    return QString::fromStdString(game.registryKey);
}

inline QString getRegistryValue(const SupportedGame& game) {
    return QString::fromStdString(game.registryValue);
}

#endif // GAMEDATA_QT_H
