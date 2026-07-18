#ifndef MAINDIALOG_H
#define MAINDIALOG_H

#include <QDialog>
#include <QCloseEvent>
#include <QMessageBox>
#include "customtitle.h"
#include "customwidget.h"

namespace Ui {
class MainDialog;
}

class MainDialog : public CustomMoveDialog
{
    Q_OBJECT

public:
    explicit MainDialog(QWidget *parent = nullptr);
    ~MainDialog();

signals:
    void SIG_close();
    void SIG_createRoom();
    void SIG_joinRoom();

public:
    void closeEvent(QCloseEvent *event);
    void setUserInfo(QString name);

private slots:
    void on_pb_create_clicked();
    void on_pb_join_clicked();

private:
    Ui::MainDialog *ui;
    CustomTitle*  m_title;
};

#endif // MAINDIALOG_H
