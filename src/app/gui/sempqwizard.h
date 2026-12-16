/*
    sempqwizard.h : Makes a SEMPQ. The pages are the introduction, the settings
    (sempqsettingspage.h), the program (sempqtargetpage.h), the plugins
    (pluginpage.h), and the progress, as the SEMPQ is made (sempqprogresspage.h).
*/

#ifndef SEMPQWIZARD_H
#define SEMPQWIZARD_H

#include <QWizard>
#include <QWizardPage>

#include "sempq/SEMPQParamsBuilder.h"
#include "sempq/SEMPQCreator.h"
#include "app/gui/sempqsettingspage.h"
#include "app/gui/sempqtargetpage.h"
#include "app/gui/sempqprogresspage.h"

class PluginPage;

class SEMPQIntroPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit SEMPQIntroPage(QWidget *parent = nullptr);
};

class SEMPQWizard : public QWizard
{
    Q_OBJECT

public:
    explicit SEMPQWizard(QWidget *parent = nullptr);

    void accept() override;
    void reject() override;

protected:
    // Leaving the plugin page, for the page that makes the SEMPQ and can't be
    // gone back from, the parameters are checked first (checkSEMPQParams), so
    // that what's wrong can still be put right
    bool validateCurrentPage() override;

public:

    // What the SEMPQ is to be made from, as entered on the pages, with its text
    // in the system code page. Asks the ticked plugins for their files, so it's
    // for the wizard's own thread. Returns false, with the reason, if something
    // entered can't be used.
    bool buildCreationParams(SEMPQCreationParams &params, QString &errorMessage);

private:
    SEMPQIntroPage *introPage;
    SEMPQSettingsPage *settingsPage;
    SEMPQTargetPage *targetPage;
    PluginPage *pluginPage;
    SEMPQProgressPage *progressPage;
};

#endif // SEMPQWIZARD_H
