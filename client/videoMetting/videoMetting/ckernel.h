#ifndef CKERNEL_H
#define CKERNEL_H

#include <QObject>
#include "logindialog.h"
#include "maindialog.h"
#include "createroomdialog.h"
#include "joinroomdialog.h"
#include "meetingdialog.h"
#include "audio/AudioEngine.h"
#include "TcpClientMediator.h"
#include "packdef.h"

class CKernel;
typedef void (CKernel::*PFUN)(uint socket,char* buf,int nlen);

//单例
class CKernel : public QObject
{
    Q_OBJECT
private:
    explicit CKernel(QObject *parent = nullptr);
    ~CKernel();
    CKernel( const CKernel& kernel){}

signals:

public:
    static CKernel* getInstance()
    {
        static CKernel kernel;
        return &kernel;
    }
public slots:
    //设置协议映射关系
    void setNetMap();
    //初始化配置
    void initConfig();

    //回收
    void slot_destroy();
    //网络处理
    void slot_dealData(uint socket,char* buf,int nlen);

    //登录/注册按钮响应
    void slot_loginCommit(QString tel, QString passwordHash);
    void slot_registerCommit(QString tel, QString name, QString passwordHash);

    //网络处理函数
    void slot_dealLoginRs(uint socket,char* buf,int nlen);
    void slot_dealRegisterRs(uint socket,char* buf,int nlen);

    //房间协议响应
    void slot_dealCreateRoomRs(uint socket, char* buf, int nlen);
    void slot_dealJoinRoomRs(uint socket, char* buf, int nlen);
    void slot_dealLeaveRoomRs(uint socket, char* buf, int nlen);

    //大厅 → 弹窗
    void slot_showCreateRoomDialog();
    void slot_showJoinRoomDialog();

    //弹窗确认 → 发包
    void slot_createRoom(QString roomName, QString password);
    void slot_joinRoom(int roomId, QString password, QString userName);

    //离开房间 → 发包
    void slot_leaveRoom(int userid, int roomId);

    //音频协议响应
    void slot_dealAudioRegisterRs(uint socket, char* buf, int nlen);
    void slot_dealAudioUnregisterRs(uint socket, char* buf, int nlen);
    void slot_dealRoomMembersSync(uint socket, char* buf, int nlen);

    //音频控制
    void slot_startAudio(int roomId);
    void slot_stopAudio();
    void slot_onMuteChanged(bool muted);

    //UDP 音频数据
    void slot_dealAudioData(uint socket, char* buf, int nlen);

    //客户端发送数据
    void slot_clientSendData( uint socket,char* buf,int nlen );
private:
    PFUN            m_netMap[_DEF_PROTOCOL_COUNT];
    LoginDialog*    m_loginDialog;
    MainDialog*     m_mainDialog;
    CreateRoomDialog* m_createRoomDialog;
    JoinRoomDialog*  m_joinRoomDialog;
    MeetingDialog*   m_meetingDialog;
    INetMediator*   m_client;
    int             m_userid;
    QString         m_serverIP;
    QString         m_tel;       // 用户手机号
    QString         m_name;      // 用户昵称
    AudioEngine*    m_audioEngine;
    INetMediator*   m_udpClient;
    int             m_currentRoomId;
};

#endif // CKERNEL_H
