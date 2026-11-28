/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

// tst_mpqpage.cpp : Tests the patch wizard's MPQ page, in a wizard of its own.
// Its settings are kept under a name of the tests' own, and removed after
// each test.

#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QTreeWidget>
#include <QSettings>
#include <QTemporaryDir>
#include <QWizard>
#include "app/gui/mpqpage.h"
#include "core/PatcherLimits.h"

class MPQPageTests : public QObject
{
	Q_OBJECT

private:
	QScopedPointer<QTemporaryDir> dir;

	struct Wizard
	{
		QWizard wizard;
		MPQSelectionPage* page;

		Wizard()
		{
			page = new MPQSelectionPage(&wizard);
			wizard.addPage(page);
			wizard.restart();
		}

		QTreeWidget* list() const { return page->findChild<QTreeWidget*>(); }
		QString warning() const
		{
			for (QLabel* label : page->findChildren<QLabel*>())
			{
				if (!label->isHidden() && !label->text().isEmpty())
					return label->text();
			}
			return QString();
		}
	};

	QString existing(const QString& name) const
	{
		const QString path = QDir::toNativeSeparators(dir->filePath(name));
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			qFatal("Could not create a file");
		return path;
	}

	QString missing(const QString& name) const
	{
		return QDir::toNativeSeparators(dir->filePath(name));
	}

	static void remember(const QList<QPair<QString, bool>>& mpqs)
	{
		QSettings settings;
		for (int i = 0; i < mpqs.size(); i++)
		{
			settings.setValue(QString("PatchWizard/MPQ/mpqs/%1/path").arg(i), mpqs[i].first);
			settings.setValue(QString("PatchWizard/MPQ/mpqs/%1/checked").arg(i), mpqs[i].second);
		}
		settings.sync();
	}

	static QStringList rememberedPaths()
	{
		QSettings settings;
		QStringList paths;
		for (int i = 0; settings.contains(QString("PatchWizard/MPQ/mpqs/%1/path").arg(i)); i++)
			paths << settings.value(QString("PatchWizard/MPQ/mpqs/%1/path").arg(i)).toString();
		return paths;
	}

private slots:
	void initTestCase()
	{
		QCoreApplication::setOrganizationName("MPQDraftTests");
		QCoreApplication::setApplicationName("MPQPageTests");
	}

	void init()
	{
		dir.reset(new QTemporaryDir());
	}

	void cleanup()
	{
		QSettings().clear();
	}

	// The buttons are enabled by the one selected entry, and used to move the current
	// one, which a drag left on another entry
	void afterADragTheMoveButtonsMoveTheDraggedEntry()
	{
		const QString a = existing("A.mpq"), b = existing("B.mpq"), c = existing("C.mpq");
		remember({{a, true}, {b, true}, {c, true}});
		Wizard w;
		MPQTreeWidget* list = static_cast<MPQTreeWidget*>(w.list());
		list->setCurrentItem(list->topLevelItem(2));
		list->dropped(nullptr, 0);
		QCOMPARE(rememberedPaths(), QStringList({c, a, b}));
		QCOMPARE(list->selectedItems().size(), 1);

		QMetaObject::invokeMethod(w.page, "onMoveDownClicked");
		QCOMPARE(rememberedPaths(), QStringList({a, c, b}));
		QMetaObject::invokeMethod(w.page, "onMoveUpClicked");
		QCOMPARE(rememberedPaths(), QStringList({c, a, b}));
	}

	// Such as on a removable drive that isn't there now
	void missingMPQsStayInTheList()
	{
		const QString mod = existing("mod.mpq"), away = missing("away.mpq");
		remember({{mod, true}, {away, false}});
		Wizard w;
		QCOMPARE(w.list()->topLevelItemCount(), 2);

		// Which saves the list
		w.list()->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
		QCOMPARE(rememberedPaths(), QStringList({mod, away}));
	}

	// The game would start without part of the mod
	void aTickedMissingMPQStopsTheWizard()
	{
		remember({{existing("mod.mpq"), true}, {missing("away.mpq"), true}});
		Wizard w;
		QVERIFY(!w.page->isComplete());
		QVERIFY2(w.warning().contains("away.mpq"), qPrintable(w.warning()));

		w.list()->topLevelItem(1)->setCheckState(0, Qt::Unchecked);
		QVERIFY(w.page->isComplete());
	}

	void anUntickedMissingMPQIsOnlyShown()
	{
		remember({{existing("mod.mpq"), true}, {missing("away.mpq"), false}});
		Wizard w;
		QVERIFY(w.page->isComplete());
		QCOMPARE(w.page->getSelectedMPQs(), QStringList({existing("mod.mpq")}));
	}

	// Next was disabled without saying why
	void tooManyTickedMPQsAreExplainedWhenThePageOpens()
	{
		QList<QPair<QString, bool>> mpqs;
		for (int i = 0; i <= MAX_PATCH_MPQS; i++)
			mpqs.append({existing(QString("mod%1.mpq").arg(i)), true});
		remember(mpqs);
		Wizard w;
		QVERIFY(!w.page->isComplete());
		QVERIFY2(w.warning().contains(QString::number(MAX_PATCH_MPQS)), qPrintable(w.warning()));
	}
};

QTEST_MAIN(MPQPageTests)
#include "tst_mpqpage.moc"
