#ifndef JOINROOMDIALOG_H
#define JOINROOMDIALOG_H

#include <QDialog>

namespace Ui {
class JoinRoomDialog;
}

class JoinRoomDialog : public QDialog
{
    Q_OBJECT

public:
    explicit JoinRoomDialog(QWidget *parent = nullptr);
    ~JoinRoomDialog();

signals:
    void SIG_joinRoom(int roomId, QString password, QString userName);

private slots:
    void on_pb_join_clicked();
    void on_pb_cancel_clicked();

private:
    Ui::JoinRoomDialog *ui;
};

#endif // JOINROOMDIALOG_H
