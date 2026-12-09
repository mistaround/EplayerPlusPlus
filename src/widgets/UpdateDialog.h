#ifndef UPDATEDIALOG_H
#define UPDATEDIALOG_H

#include "services/ReleaseUpdater.h"

#include <QDialog>

class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTemporaryDir;

class UpdateDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit UpdateDialog(QWidget *parent = nullptr);
    ~UpdateDialog() override;

private:
    void check();
    void download();
    void install();
    void setBusy(bool busy);
    void showRelease(const UpdateRelease &release);

    ReleaseUpdater m_updater;
    UpdatePackage m_package;
    UpdateRelease m_release;
    QString m_destination;
    std::unique_ptr<QTemporaryDir> m_installerDir;
    QLabel *m_status;
    QPlainTextEdit *m_notes;
    QProgressBar *m_progress;
    QPushButton *m_check;
    QPushButton *m_download;
    QPushButton *m_cancel;
    QPushButton *m_install;
    QPushButton *m_openRelease;
};

#endif
