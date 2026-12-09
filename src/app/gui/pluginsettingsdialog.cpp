/*
	The contents of this file are subject to the Common Development and Distribution License Version 1.0 (the "License"); you may not use this file except in compliance with the License. You may obtain a copy of the License at http://www.sun.com/cddl/cddl.html.

	Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License for the specific language governing rights and limitations under the License.

	The Initial Developer of the Original Code is Justin Olbrantz. The Original Code Copyright (C) 2008 Justin Olbrantz. All Rights Reserved.
*/

#include "app/gui/pluginsettingsdialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

PluginSettingsDialog::PluginSettingsDialog(const QString &pluginName, const std::vector<PluginSetting> &settings,
                                           const PluginManager::SettingValues &values, Validator validator, QWidget *parent)
    : QDialog(parent), settings(settings), validator(validator)
{
    setWindowTitle(tr("Settings for %1").arg(pluginName));

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout();
    layout->addLayout(form);

    for (const PluginSetting &setting : settings) {
        auto given = values.find(setting.name);
        const QString value = QString::fromStdString(given == values.end() ? setting.defaultValue : given->second);
        // Required settings are marked, and plugins' text is shown as it is, not as HTML
        QString label = QString::fromStdString(setting.label);
        if (setting.required) {
            label = tr("%1 (required)").arg(label);
        }
        const QString help = QString::fromStdString(setting.description);

        QWidget *editor = nullptr;
        QWidget *row = nullptr;
        switch (setting.type) {
        case PluginSetting::File:
        case PluginSetting::Output: {
            // A file the plugin writes may not be there yet, and may be in the game's folder, by its name alone
            const bool output = setting.type == PluginSetting::Output;
            QLineEdit *edit = new QLineEdit(QDir::toNativeSeparators(value), this);
            QPushButton *browse = new QPushButton(tr("Browse..."), this);
            QStringList patterns;
            for (const std::string &extension : setting.extensions) {
                patterns << "*." + QString::fromStdString(extension);
            }
            const QString filter = patterns.isEmpty() ? tr("All Files (*.*)")
                : tr("%1 (%2)").arg(QString::fromStdString(setting.label), patterns.join(' '));
            connect(browse, &QPushButton::clicked, this, [this, edit, filter, output]() {
                const QString start = edit->text().isEmpty() ? QString() : QFileInfo(edit->text()).absolutePath();
                const QString file = output
                    ? QFileDialog::getSaveFileName(this, tr("Choose a File"), start, filter, nullptr, QFileDialog::DontConfirmOverwrite)
                    : QFileDialog::getOpenFileName(this, tr("Choose a File"), start, filter);
                if (!file.isEmpty()) {
                    edit->setText(QDir::toNativeSeparators(file));
                }
            });
            QWidget *fileRow = new QWidget(this);
            QHBoxLayout *fileLayout = new QHBoxLayout(fileRow);
            fileLayout->setContentsMargins(0, 0, 0, 0);
            fileLayout->addWidget(edit);
            fileLayout->addWidget(browse);
            editor = edit;
            row = fileRow;
            break;
        }
        case PluginSetting::Text:
            editor = new QLineEdit(value, this);
            break;
        case PluginSetting::Bool: {
            QCheckBox *check = new QCheckBox(this);
            check->setChecked(value == "1");
            editor = check;
            break;
        }
        case PluginSetting::Choice: {
            QComboBox *combo = new QComboBox(this);
            // A setting that needn't have a value, and has no default, can be left without one
            if (!setting.required && setting.defaultValue.empty()) {
                combo->addItem(tr("(None)"), QString());
            }
            for (const PluginSettingChoice &choice : setting.choices) {
                combo->addItem(QString::fromStdString(choice.label), QString::fromStdString(choice.value));
            }
            const int index = combo->findData(value);
            combo->setCurrentIndex(index >= 0 ? index : 0);
            editor = combo;
            break;
        }
        }

        editor->setToolTip(help);
        QLabel *labelWidget = new QLabel(label, this);
        labelWidget->setTextFormat(Qt::PlainText);
        labelWidget->setToolTip(help);
        form->addRow(labelWidget, row ? row : editor);
        if (!help.isEmpty()) {
            QLabel *helpLabel = new QLabel(help, this);
            helpLabel->setTextFormat(Qt::PlainText);
            helpLabel->setWordWrap(true);
            helpLabel->setEnabled(false);  // Shown greyed, as help rather than a value
            form->addRow(QString(), helpLabel);
        }
        editors.append(editor);
    }

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &PluginSettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &PluginSettingsDialog::reject);
    layout->addWidget(buttons);
}

PluginManager::SettingValues PluginSettingsDialog::values() const
{
    PluginManager::SettingValues result;
    for (int i = 0; i < editors.size(); i++) {
        const PluginSetting &setting = settings[i];
        QString value;
        switch (setting.type) {
        case PluginSetting::File: {
            value = static_cast<QLineEdit *>(editors[i])->text().trimmed();
            if (!value.isEmpty()) {
                value = QDir::toNativeSeparators(QFileInfo(value).absoluteFilePath());
            }
            break;
        }
        case PluginSetting::Text:
            value = static_cast<QLineEdit *>(editors[i])->text();
            break;
        case PluginSetting::Output:
            value = static_cast<QLineEdit *>(editors[i])->text().trimmed();
            break;
        case PluginSetting::Bool:
            value = static_cast<QCheckBox *>(editors[i])->isChecked() ? "1" : "0";
            break;
        case PluginSetting::Choice:
            value = static_cast<QComboBox *>(editors[i])->currentData().toString();
            break;
        }
        result[setting.name] = value.toStdString();
    }
    return result;
}

QString PluginSettingsDialog::displayValue(const PluginSetting &setting, const std::string &value)
{
    switch (setting.type) {
    case PluginSetting::Bool:
        return value == "1" ? tr("Yes") : tr("No");
    case PluginSetting::Choice:
        for (const PluginSettingChoice &choice : setting.choices) {
            if (choice.value == value) {
                return QString::fromStdString(choice.label);
            }
        }
        break;
    default:
        break;
    }
    return value.empty() ? tr("(None)") : QString::fromStdString(value);
}

void PluginSettingsDialog::accept()
{
    const QString problem = validator ? validator(values()) : QString();
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("Settings Not Valid"), problem);
        return;
    }
    QDialog::accept();
}
