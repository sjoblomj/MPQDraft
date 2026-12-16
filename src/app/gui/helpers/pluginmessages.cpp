/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/pluginmessages.h"
#include "app/gui/helpers/coremessagetext.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QMessageBox>

namespace {
class PluginMessages
{
    Q_DECLARE_TR_FUNCTIONS(PluginMessages)
};
}

QString plainHtml(const QString &text)
{
    return text.toHtmlEscaped().replace('\n', "<br>");
}

void showPluginLoadError(QWidget *parent, const QString &path, const QString &error)
{
    QMessageBox::warning(parent, PluginMessages::tr("Failed to Load Plugin"),
                         PluginMessages::tr("Failed to load plugin from:\n%1\n\n%2").arg(path, error));
}

void showPluginCrashed(QWidget *parent, const QString &path)
{
    QMessageBox::critical(parent, PluginMessages::tr("Plugins Can't Be Used"),
                          PluginMessages::tr("%1 (crashed MPQDraft when it was loaded)").arg(QFileInfo(path).fileName()).toHtmlEscaped()
                          + "<br><br>" + PluginMessages::tr("It isn't loaded again unless it's added again."));
}

// Every message, errors first, each with its plugin's name
static QString messageList(const std::vector<PluginManager::ReadinessMessage> &messages)
{
    QString list;
    for (bool errors : {true, false}) {
        for (const PluginManager::ReadinessMessage &message : messages) {
            if (message.error == errors) {
                list += QString("<li><b>%1</b> (%2): %3</li>")
                    .arg(QString::fromStdString(message.pluginName).toHtmlEscaped(),
                         message.error ? PluginMessages::tr("error") : PluginMessages::tr("warning"),
                         coreMessageText(message.text).toHtmlEscaped());
            }
        }
    }
    return "<ul>" + list + "</ul>";
}

bool confirmPlugins(QWidget *parent, const PluginSelection::Outcome &outcome, bool onPage)
{
    switch (outcome.state) {
    case PluginSelection::Outcome::Ready:
        return true;

    case PluginSelection::Outcome::Warned:
        return QMessageBox::warning(parent, PluginMessages::tr("Plugin Warnings"),
                                    PluginMessages::tr("These plugins warn about possible problems:") + messageList(outcome.messages)
                                    + PluginMessages::tr("Do you want to continue?"),
                                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;

    case PluginSelection::Outcome::Refused: {
        QString list;
        for (const QPair<QString, QString> &plugin : outcome.refused) {
            const QString name = plugin.first.toHtmlEscaped();
            list += plugin.second.isEmpty() ? QString("<li>%1</li>").arg(name)
                : QString("<li><b>%1</b>: %2</li>").arg(name, plainHtml(plugin.second));
        }
        QMessageBox::critical(parent, PluginMessages::tr("Plugins Can't Be Used"),
                              (onPage ? PluginMessages::tr("These plugins can't be used with this program, and have been unticked:")
                                  : PluginMessages::tr("These plugins can't be used with this program:"))
                              + "<ul>" + list + "</ul>");
        return false;
    }

    case PluginSelection::Outcome::Failed:
        QMessageBox::critical(parent, PluginMessages::tr("Error"), outcome.error);
        return false;

    case PluginSelection::Outcome::NotReady:
        QMessageBox::critical(parent, PluginMessages::tr("Plugins Not Ready"),
                              PluginMessages::tr("These plugins can't be used as things are:") + messageList(outcome.messages)
                              + (onPage ? PluginMessages::tr("Change what's selected, configure the plugins, or untick them.") : QString()));
        return false;
    }
    return false;
}
