#ifndef MEETINGDIALOG_H
#define MEETINGDIALOG_H

#include <QDialog>
#include <QCloseEvent>
#include "customtitle.h"
#include "customwidget.h"
#include <QProgressBar>
#include <QTimer>
#include <atomic>

namespace Ui {
class MeetingDialog;
}

class MeetingDialog : public CustomMoveDialog
{
    Q_OBJECT

public:
    explicit MeetingDialog(QWidget *parent = nullptr);
    ~MeetingDialog();

    void setRoomInfo(int roomId, QString roomName);
    void setUserId(int userid);
    int  getUserId();

signals:
    void SIG_close();
    void SIG_leaveRoom(int userid, int roomId);
    void SIG_muteChanged(bool muted);

public:
    void closeEvent(QCloseEvent *event);
    void setVolumeAtomic(std::atomic<float>* pVol) { m_pCurrentVolume = pVol; }
    void startAudioTimer();
    void stopAudioTimer();

private slots:
    void on_pb_leave_clicked();
    void on_pb_mute_clicked();
    void on_audioTimer_timeout();
    void updateMuteButton();   // 根据 m_isMuted 绘制麦克风图标

private:
    Ui::MeetingDialog *ui;
    CustomTitle*  m_title;
    int           m_roomId;
    int           m_userid;
    QProgressBar* m_volumeBar;
    QTimer*       m_audioTimer;
    bool          m_isMuted;
    std::atomic<float>* m_pCurrentVolume;
};

#endif // MEETINGDIALOG_H
