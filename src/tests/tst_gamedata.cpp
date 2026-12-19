/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_gamedata.cpp : Finding a game in the table of supported games
// (core/GameData.h), on any system

#include <QtTest>
#include <string>
#include "core/GameData.h"

class GameDataTests : public QObject
{
	Q_OBJECT

private slots:
	// As the command line names them, in any case
	void aComponentIsFoundByAnyOfItsAliases()
	{
		for (const SupportedGame& game : getSupportedGames())
		{
			for (const GameComponent& component : game.components)
			{
				for (const std::string& alias : component.aliases)
				{
					const SupportedGame* foundGame = nullptr;
					const GameComponent* foundComponent = nullptr;
					QVERIFY2(findComponentByAlias(alias, foundGame, foundComponent), alias.c_str());
					QCOMPARE(foundGame, &game);
					QCOMPARE(foundComponent, &component);
				}
			}
		}

		const SupportedGame* game = nullptr;
		const GameComponent* component = nullptr;
		QVERIFY(findComponentByAlias("STARCRAFT", game, component));
		QCOMPARE(QString::fromStdString(component->aliases[0]), QString("starcraft"));
		QCOMPARE(QString::fromStdString(game->gameName), QString("Starcraft"));
	}

	// The expansions' short aliases end in x
	void expansionsAndWarcraftIIBNEHaveTheirShortAliases()
	{
		const SupportedGame* game = nullptr;
		const GameComponent* component = nullptr;
		QVERIFY(findComponentByAlias("d1x", game, component));
		QCOMPARE(QString::fromStdString(component->aliases[0]), QString("hellfire"));
		QVERIFY(findComponentByAlias("war3x", game, component));
		QCOMPARE(QString::fromStdString(component->aliases[0]), QString("frozenthrone"));
		QVERIFY(findComponentByAlias("wc3x", game, component));
		QCOMPARE(QString::fromStdString(component->aliases[0]), QString("frozenthrone"));
		QVERIFY(findComponentByAlias("bne", game, component));
		QCOMPARE(QString::fromStdString(game->gameName), QString("Warcraft II BNE"));

		QVERIFY(!findComponentByAlias("d1e", game, component));
		QVERIFY(!findComponentByAlias("war3e", game, component));
		QVERIFY(!findComponentByAlias("wc3e", game, component));
	}

	void anUnknownAliasIsntFound()
	{
		const SupportedGame* game = nullptr;
		const GameComponent* component = nullptr;
		QVERIFY(!findComponentByAlias("nosuchgame", game, component));
		QVERIFY(!findComponentByAlias("", game, component));
		QVERIFY(!game);
		QVERIFY(!component);
	}

	// The game a component in the table is one of
	void aComponentsGameIsTheOneItsIn()
	{
		for (const SupportedGame& game : getSupportedGames())
		{
			for (const GameComponent& component : game.components)
				QCOMPARE(gameOf(&component), &game);
		}

		// Only the table's own
		const GameComponent copy = getSupportedGames()[0].components[0];
		QVERIFY(!gameOf(&copy));
		QVERIFY(!gameOf(nullptr));
	}

	// Lords of Magic SE is started again by another program, which MPQDraft
	// can't follow, unless its parameters start with these
	void aGamesOwnParametersComeBeforeTheUsers()
	{
		QCOMPARE(parametersForProgram("C:\\Sierra\\lomse.exe", ""), std::string("/*"));
		QCOMPARE(parametersForProgram("LOMSE.EXE", "-x \"a b\""), std::string("/* -x \"a b\""));
	}

	// As someone who knew of them has given
	void aGamesOwnParametersArentGivenTwice()
	{
		QCOMPARE(parametersForProgram("LOMSE.exe", "/*"), std::string("/*"));
		QCOMPARE(parametersForProgram("LOMSE.exe", "/* -x"), std::string("/* -x"));
		QCOMPARE(parametersForProgram("LOMSE.exe", "  /* -x"), std::string("  /* -x"));
	}

	void otherProgramsGetTheirParametersAsTheyAre()
	{
		QCOMPARE(parametersForProgram("C:\\LOMSE\\StarCraft.exe", "-x"), std::string("-x"));
		QCOMPARE(parametersForProgram("Other.exe", ""), std::string());
		QCOMPARE(parametersForProgram("", "-x"), std::string("-x"));
	}

	// With its own parameters it doesn't start itself again, so it's the first one that's patched
	void lordsOfMagicIsntShunted()
	{
		const SupportedGame* game = nullptr;
		const GameComponent* component = nullptr;
		QVERIFY(findComponentByAlias("lomse", game, component));
		QCOMPARE(component->shuntCount, 0);
	}
};

QTEST_GUILESS_MAIN(GameDataTests)
#include "tst_gamedata.moc"
