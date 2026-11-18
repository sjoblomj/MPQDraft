/*
    MPQSelectionPage - The patch wizard's page for choosing the MPQs to load
*/

#ifndef MPQPAGE_H
#define MPQPAGE_H

#include <QWizardPage>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>

//=============================================================================
// Page 2: Select MPQ Files
//=============================================================================
class MPQSelectionPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit MPQSelectionPage(QWidget *parent = nullptr);

    QStringList getSelectedMPQs() const;
    bool isComplete() const override;
    bool validatePage() override;
    void initializePage() override;
    void cleanupPage() override;

private slots:
    void onAddClicked();
    void onAddFolderClicked();
    void onRemoveClicked();
    void onMoveUpClicked();
    void onMoveDownClicked();
    void onItemChanged();
    void onSelectionChanged();

private:
    void validateMPQList();
    void addMPQFile(const QString &fileName, bool checked);
    void saveSettings();
    void loadSettings();

    QString lastMPQDirectory;

    QListWidget *mpqListWidget;
    QPushButton *addButton;
    QPushButton *addFolderButton;
    QPushButton *removeButton;
    QPushButton *moveUpButton;
    QPushButton *moveDownButton;
    QLabel *warningLabel;
};

#endif // MPQPAGE_H
