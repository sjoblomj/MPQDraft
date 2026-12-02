/*
    SEMPQSettingsPage - The SEMPQ wizard's settings: its name, output, MPQ and icon
*/

#ifndef SEMPQSETTINGSPAGE_H
#define SEMPQSETTINGSPAGE_H

#include <QWizardPage>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>

//=============================================================================
// Page 1: SEMPQ Settings
//=============================================================================
class SEMPQSettingsPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit SEMPQSettingsPage(QWidget *parent = nullptr);

    QString getSEMPQName() const;
    QString getMPQPath() const;
    QString getIconPath() const;
    QString getOutputPath() const;

    // Override to validate page completion
    bool isComplete() const override;
    bool validatePage() override;
    void initializePage() override;
    void cleanupPage() override;

private slots:
    void onBrowseMPQClicked();
    void onBrowseIconClicked();
    void onBrowseOutputClicked();
    void onMPQPathChanged();
    void onIconPathChanged();
    void onOutputPathChanged();

private:
    void validateMPQPath();
    void validateIconPath();
    void validateOutputPath();
    bool isMPQPathValid() const;
    bool isIconPathValid(QString *errorMessage = nullptr) const;
    bool isOutputPathValid(QString *errorMessage = nullptr) const;
    void updateIconPreview();
    void saveSettings();
    void loadSettings();

    QLineEdit *sempqNameEdit;
    QLineEdit *mpqPathEdit;
    QLineEdit *iconPathEdit;
    QLineEdit *outputPathEdit;
    QPushButton *browseMPQButton;
    QPushButton *browseIconButton;
    QPushButton *browseOutputButton;
    QLabel *mpqIconLabel;
    QLabel *iconPreviewLabel;
    QLabel *outputIconLabel;
};

#endif // SEMPQSETTINGSPAGE_H
