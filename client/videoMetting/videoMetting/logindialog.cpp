#include "logindialog.h"
#include "ui_logindialog.h"
#include <QCryptographicHash>

LoginDialog::LoginDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::LoginDialog),
    m_isLoginMode(true)
{
    ui->setupUi(this);

    this->setMinimumSize(400, 280);
    this->resize(510, 300);

    setLoginMode();
}

LoginDialog::~LoginDialog()
{
    delete ui;
}

void LoginDialog::setLoginMode()
{
    m_isLoginMode = true;

    this->setWindowTitle("登录");

    ui->lb_name->setText("手机号");
    ui->lb_passwd->setText("密码");
    ui->le_passwd->setEchoMode(QLineEdit::Password);

    // 显示登录用控件
    ui->lb_passwd->show();
    ui->le_passwd->show();

    // 隐藏注册专属控件
    ui->lb_name_reg->hide();
    ui->le_name_reg->hide();
    ui->lb_passwd_reg->hide();
    ui->le_passwd_reg->hide();

    ui->pb_switch->setText("没有账号？去注册");
    ui->pb_commit->setText("登录");

    ui->le_name->setPlaceholderText("请输入手机号");
    ui->le_passwd->setPlaceholderText("请输入密码");
}

void LoginDialog::setRegisterMode()
{
    m_isLoginMode = false;

    this->setWindowTitle("注册");

    ui->lb_name->setText("手机号");

    // 隐藏登录用密码控件
    ui->lb_passwd->hide();
    ui->le_passwd->hide();

    // 显示注册专属控件
    ui->lb_name_reg->show();
    ui->le_name_reg->show();
    ui->lb_passwd_reg->show();
    ui->le_passwd_reg->show();

    ui->pb_switch->setText("已有账号？去登录");
    ui->pb_commit->setText("注册");

    ui->le_name->clear();
    ui->le_passwd_reg->clear();

    ui->le_name->setPlaceholderText("请输入手机号");
    ui->le_name_reg->setPlaceholderText("请输入昵称");
    ui->le_passwd_reg->setPlaceholderText("请输入密码");
}

void LoginDialog::on_pb_switch_clicked()
{
    if (m_isLoginMode) {
        setRegisterMode();
    } else {
        setLoginMode();
    }
}

bool LoginDialog::validateInput()
{
    QString tel = ui->le_name->text().trimmed();

    if (tel.isEmpty() || tel.length() != 11) {
        QMessageBox::warning(this, "提示", "请输入11位手机号");
        ui->le_name->setFocus();
        return false;
    }
    for (int i = 0; i < tel.length(); i++) {
        if (!tel[i].isDigit()) {
            QMessageBox::warning(this, "提示", "手机号只能包含数字");
            ui->le_name->setFocus();
            return false;
        }
    }

    QString pwd = m_isLoginMode ? ui->le_passwd->text() : ui->le_passwd_reg->text();
    if (pwd.length() < 6 || pwd.length() > 20) {
        QMessageBox::warning(this, "提示", "密码长度需要6-20位");
        (m_isLoginMode ? ui->le_passwd : ui->le_passwd_reg)->setFocus();
        return false;
    }

    if (!m_isLoginMode) {
        QString name = ui->le_name_reg->text().trimmed();
        if (name.isEmpty()) {
            QMessageBox::warning(this, "提示", "请输入昵称");
            ui->le_name_reg->setFocus();
            return false;
        }
        if (name.length() > 40) {
            QMessageBox::warning(this, "提示", "昵称不能超过40个字符");
            ui->le_name_reg->setFocus();
            return false;
        }
    }

    return true;
}

void LoginDialog::on_pb_commit_clicked()
{
    if (!validateInput()) return;

    QString tel = ui->le_name->text().trimmed();
    QString pwd = m_isLoginMode ? ui->le_passwd->text() : ui->le_passwd_reg->text();

    QString hash = QCryptographicHash::hash(
        (pwd + tel).toUtf8(),
        QCryptographicHash::Sha256
    ).toHex();

    if (m_isLoginMode) {
        Q_EMIT SIG_loginCommit(tel, hash);
    } else {
        QString name = ui->le_name_reg->text().trimmed();
        Q_EMIT SIG_registerCommit(tel, name, hash);
    }
}

void LoginDialog::closeEvent(QCloseEvent *event)
{
    if (QMessageBox::question(this, "提示", "是否关闭?")
            == QMessageBox::Yes) {
        Q_EMIT SIG_close();
    } else {
        event->ignore();
    }
}
