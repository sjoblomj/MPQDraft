/*
    The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

    Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

    The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/helpers/quicklaunchwidget.h"
#include "app/gui/helpers/quicklaunchicon.h"
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyleOptionGroupBox>
#include <QVBoxLayout>

static bool isThere(const QString &path)
{
    return QFileInfo(path).isFile();
}

static bool hasAllFiles(const AppSettings::QuickLaunch &launch)
{
    for (const QString &mpq : launch.mpqs) {
        if (!isThere(mpq)) {
            return false;
        }
    }
    for (const AppSettings::PluginEntry &plugin : launch.plugins) {
        if (!isThere(plugin.path)) {
            return false;
        }
    }
    return isThere(launch.program.executablePath);
}

QuickLaunchWidget::QuickLaunchWidget(QWidget *parent)
    : QGroupBox(tr("Quick Launch"), parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *explanation = new QLabel(tr("A shortcut for starting your saved mods again, without going through the wizard."), this);
    explanation->setObjectName("quickLaunchExplanation");
    explanation->setWordWrap(true);
    layout->addWidget(explanation);

    QHBoxLayout *row = new QHBoxLayout();
    combo = new QComboBox(this);
    combo->setObjectName("quickLaunchCombo");
    combo->setIconSize(QSize(24, 24));
    // A long name doesn't widen the wizard
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(15);
    row->addWidget(combo, 1);
    launchButton = new QPushButton(tr("&Launch"), this);
    launchButton->setObjectName("quickLaunchButton");
    row->addWidget(launchButton);
    removeButton = new QPushButton(tr("&Remove"), this);
    removeButton->setObjectName("quickLaunchRemoveButton");
    row->addWidget(removeButton);
    layout->addLayout(row);

    // As high for every launch, so the page doesn't jump, and scrolled if it's longer
    summary = new QLabel(this);
    summary->setObjectName("quickLaunchSummary");
    summary->setTextFormat(Qt::RichText);
    summary->setWordWrap(true);
    summary->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    QScrollArea *summaryArea = new QScrollArea(this);
    summaryArea->setWidget(summary);
    summaryArea->setWidgetResizable(true);
    summaryArea->setFrameShape(QFrame::NoFrame);
    // Which fills its own background, so as the group box does
    QPalette summaryPalette = summaryArea->palette();
    summaryPalette.setColor(QPalette::Window, summaryPalette.color(QPalette::Base));
    summaryArea->setPalette(summaryPalette);
    summaryArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    summaryArea->setFixedHeight(QFontMetrics(summary->font()).lineSpacing() * 4);
    layout->addWidget(summaryArea);

    connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &QuickLaunchWidget::showSelected);
    connect(launchButton, &QPushButton::clicked, this, &QuickLaunchWidget::onLaunchClicked);
    connect(removeButton, &QPushButton::clicked, this, &QuickLaunchWidget::onRemoveClicked);

    reload(AppSettings::selectedQuickLaunch());
}

void QuickLaunchWidget::paintEvent(QPaintEvent *event)
{
    // Only inside the frame, as the title's upper half is above it
    QStyleOptionGroupBox option;
    initStyleOption(&option);
    const QRect frame = style()->subControlRect(QStyle::CC_GroupBox, &option, QStyle::SC_GroupBoxFrame, this);
    QPainter(this).fillRect(frame.adjusted(1, 1, -1, -1), palette().brush(QPalette::Base));
    QGroupBox::paintEvent(event);
}

void QuickLaunchWidget::reload(const QString &select)
{
    const QString name = select.isEmpty() ? combo->currentText() : select;
    launches = AppSettings::quickLaunches();
    {
        const QSignalBlocker blocker(combo);
        combo->clear();
        for (const AppSettings::QuickLaunch &launch : launches) {
            combo->addItem(quickLaunchIcon(launch), launch.name);
        }
        for (int i = 0; i < launches.size(); ++i) {
            if (launches[i].name == name) {
                combo->setCurrentIndex(i);
            }
        }
    }
    showSelected();
    setVisible(!launches.isEmpty());
}

const AppSettings::QuickLaunch *QuickLaunchWidget::selected() const
{
    const int index = combo->currentIndex();
    return index >= 0 && index < launches.size() ? &launches[index] : nullptr;
}

void QuickLaunchWidget::showSelected()
{
    const AppSettings::QuickLaunch *launch = selected();
    launchButton->setEnabled(launch && hasAllFiles(*launch));
    if (!launch) {
        summary->clear();
        return;
    }
    // To be selected again next time
    AppSettings::setSelectedQuickLaunch(launch->name);

    // A file by this name, in red if it's missing
    const auto shown = [](const QString &name, const QString &path) {
        return isThere(path) ? name.toHtmlEscaped()
            : QString("<font color='#d32f2f'>%1</font>").arg(tr("%1 (not found)").arg(name).toHtmlEscaped());
    };
    const auto listed = [](const QStringList &names) {
        return names.isEmpty() ? tr("None").toHtmlEscaped() : names.join(", ");
    };

    // The full paths are in the tooltip
    QStringList mpqs, plugins, paths;
    paths << launch->program.executablePath;
    for (const QString &mpq : launch->mpqs) {
        mpqs << shown(QFileInfo(mpq).fileName(), mpq);
        paths << mpq;
    }
    for (const AppSettings::PluginEntry &plugin : launch->plugins) {
        plugins << shown(QFileInfo(plugin.path).fileName(), plugin.path);
        paths << plugin.path;
    }
    summary->setText(QString("<b>%1</b> %2<br><b>%3</b> %4<br><b>%5</b> %6")
        .arg(tr("Game:"), shown(launch->program.name, launch->program.executablePath),
             tr("MPQs:"), listed(mpqs), tr("Plugins:"), listed(plugins)));
    summary->setToolTip("<qt>" + QDir::toNativeSeparators(paths.join("\n")).toHtmlEscaped().replace('\n', "<br>") + "</qt>");
}

void QuickLaunchWidget::onLaunchClicked()
{
    // A file may have gone missing since it was shown
    showSelected();
    if (!launchButton->isEnabled()) {
        return;
    }
    // A copy, as the list may be reloaded meanwhile
    const AppSettings::QuickLaunch launch = *selected();
    emit launchRequested(launch);
}

void QuickLaunchWidget::onRemoveClicked()
{
    const AppSettings::QuickLaunch *launch = selected();
    if (!launch) {
        return;
    }
    const QString name = launch->name;
    QMessageBox question(QMessageBox::Question, tr("Remove Quick Launch"),
                         tr("Do you want to remove \"%1\"? Its game, MPQs and plugins are kept.").arg(name),
                         QMessageBox::Yes | QMessageBox::No, this);
    question.setTextFormat(Qt::PlainText);
    question.setDefaultButton(QMessageBox::No);
    if (question.exec() == QMessageBox::Yes) {
        AppSettings::removeQuickLaunch(name);
        reload();
    }
}
