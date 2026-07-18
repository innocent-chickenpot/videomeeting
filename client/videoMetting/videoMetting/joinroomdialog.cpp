#include "joinroomdialog.h"
#include "ui_joinroomdialog.h"
#include <QMessageBox>

JoinRoomDialog::JoinRoomDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::JoinRoomDialog)
{
    ui->setupUi(this);
    this->setFixedSize(360, 280);
    this->setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
}

JoinRoomDialog::~JoinRoomDialog()
{
    delete ui;
}

void JoinRoomDialog::on_pb_cancel_clicked()
{
    this->reject();
}

void JoinRoomDialog::on_pb_join_clicked()
{
    QString idStr = ui->le_roomId->text().trimmed();
    if (idStr.isEmpty()) {
        QMessageBox::warning(this, "提示", "请输入会议号");
        ui->le_roomId->setFocus();
        return;
    }
    bool ok = false;
    int roomId = idStr.toInt(&ok);
    if (!ok || roomId <= 0) {
        QMessageBox::warning(this, "提示", "会议号必须为有效数字");
        ui->le_roomId->setFocus();
        return;
    }
    QString userName = ui->le_userName->text().trimmed();
    if (userName.isEmpty()) {
        QMessageBox::warning(this, "提示", "请输入您的名称");
        ui->le_userName->setFocus();
        return;
    }
    if (userName.length() > 40) {
        QMessageBox::warning(this, "提示", "名称不能超过40个字符");
        ui->le_userName->setFocus();
        return;
    }
    QString pwd = ui->le_password->text().trimmed();
    Q_EMIT SIG_joinRoom(roomId, pwd, userName);
    this->accept();
}
