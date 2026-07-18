#include "createroomdialog.h"
#include "ui_createroomdialog.h"
#include <QMessageBox>

CreateRoomDialog::CreateRoomDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::CreateRoomDialog)
{
    ui->setupUi(this);
    this->setFixedSize(360, 220);
    this->setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
}

CreateRoomDialog::~CreateRoomDialog()
{
    delete ui;
}

void CreateRoomDialog::on_pb_cancel_clicked()
{
    this->reject();
}

void CreateRoomDialog::on_pb_create_clicked()
{
    QString name = ui->le_name->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, "提示", "请输入会议名称");
        ui->le_name->setFocus();
        return;
    }
    if (name.length() > 40) {
        QMessageBox::warning(this, "提示", "会议名称不能超过40个字符");
        ui->le_name->setFocus();
        return;
    }
    QString pwd = ui->le_password->text().trimmed();
    if (pwd.length() > 40) {
        QMessageBox::warning(this, "提示", "密码不能超过40个字符");
        ui->le_password->setFocus();
        return;
    }
    this->close();
    Q_EMIT SIG_createRoom(name, pwd);
}
