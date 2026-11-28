// testsettings.h : Seeds what the GUI remembers, as a user would have left it,
// for the tests that drive the wizards

#ifndef TESTSETTINGS_H
#define TESTSETTINGS_H

#include <QList>
#include <QPair>
#include <QString>
#include "app/gui/helpers/appsettings.h"

// The wizard's plugins, listed in this order, each ticked or not
inline void seedPlugins(AppSettings::Wizard wizard, const QList<QPair<QString, bool>>& plugins)
{
	AppSettings::PluginPage page = AppSettings::pluginPage(wizard);
	page.plugins.clear();
	for (const QPair<QString, bool>& plugin : plugins)
	{
		AppSettings::PluginEntry entry;
		entry.path = plugin.first;
		entry.checked = plugin.second;
		page.plugins << entry;
	}
	AppSettings::setPluginPage(wizard, page);
}

// The patch wizard's MPQs, listed in this order, each ticked or not
inline void seedMPQs(const QList<QPair<QString, bool>>& mpqs)
{
	AppSettings::MPQPage page = AppSettings::mpqPage();
	page.mpqs.clear();
	for (const QPair<QString, bool>& mpq : mpqs)
	{
		AppSettings::MPQEntry entry;
		entry.path = mpq.first;
		entry.checked = mpq.second;
		page.mpqs << entry;
	}
	AppSettings::setMPQPage(page);
}

#endif // TESTSETTINGS_H
