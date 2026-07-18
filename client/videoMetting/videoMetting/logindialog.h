#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H

#include <QDialog>
#include <QCloseEvent>
#include <QMessageBox>

namespace Ui {
class LoginDialog;
}

class LoginDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LoginDialog(QWidget *parent = nullptr);
    ~LoginDialog();

signals:
    void SIG_close();
    void SIG_loginCommit(QString tel, QString passwordHash);
    void SIG_registerCommit(QString tel, QString name, QString passwordHash);

public:
    void closeEvent(QCloseEvent *event);

public:
    void setLoginMode();
    void setRegisterMode();

private slots:
    void on_pb_commit_clicked();
    void on_pb_switch_clicked();

private:
    bool validateInput();

private:
    Ui::LoginDialog *ui;
    bool m_isLoginMode;
};

#endif // LOGINDIALOG_H
