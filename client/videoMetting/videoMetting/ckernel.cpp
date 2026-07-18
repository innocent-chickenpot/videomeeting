#include "ckernel.h"
#include"qDebug"
#include <QMessageBox>
#include "UdpMediator.h"

//通过宏定义化简
#define NetMap(x)  m_netMap[ x - _DEF_PROTOCOL_BASE ]


//协议映射关系
void CKernel::setNetMap()
{
    memset( m_netMap , 0 , sizeof(PFUN ));

    NetMap(_DEF_PACK_LOGIN_RS)      = &CKernel::slot_dealLoginRs;
    NetMap(_DEF_PACK_REGISTER_RS)   = &CKernel::slot_dealRegisterRs;
    NetMap(_DEF_PACK_CREATE_ROOM_RS) = &CKernel::slot_dealCreateRoomRs;
    NetMap(_DEF_PACK_JOIN_ROOM_RS)  = &CKernel::slot_dealJoinRoomRs;
    NetMap(_DEF_PACK_LEAVE_ROOM_RS) = &CKernel::slot_dealLeaveRoomRs;
    NetMap(_DEF_PACK_AUDIO_REGISTER_RS)   = &CKernel::slot_dealAudioRegisterRs;
    NetMap(_DEF_PACK_AUDIO_UNREGISTER_RS) = &CKernel::slot_dealAudioUnregisterRs;
    NetMap(_DEF_PACK_ROOM_MEMBERS_SYNC)   = &CKernel::slot_dealRoomMembersSync;
}
#include<QSettings>
#include<QApplication>
#include<QFileInfo>
//初始化配置
void CKernel::initConfig()
{
    m_serverIP = _DEF_SERVER_IP;
    // 路径设置  exe 同级的目录下 -> applicationDirPath config.ini
    QString path = QApplication::applicationDirPath() + "/config.ini";
    //判断是否存在
    QFileInfo info( path );
    QSettings settings( path , QSettings::IniFormat , NULL ); // 有打开 没有创建
    if( info.exists() ){
    //加载配置文件 ip  如配置文件 设置为配置文件中的ip
        //打开配置文件
        //移动到 Net 组
        settings.beginGroup( "Net");
        //读取 ip -> addr --> 赋值
        QVariant ip = settings.value( "ip" );
        QString strIP = ip.toString();
        //结束
        settings.endGroup();
        if( !strIP.isEmpty() ){
            m_serverIP = strIP;
        }
    }else{
    //没有配置文件 写入默认的ip
        settings.beginGroup( "Net");
        settings.setValue( "ip" , m_serverIP );
        settings.endGroup();
    }
    qDebug() << m_serverIP;
}


CKernel::CKernel(QObject *parent) : QObject(parent), m_userid(0)
    , m_audioEngine(nullptr)
    , m_udpClient(nullptr)
    , m_currentRoomId(0)
{
    //设置协议映射关系
    setNetMap();
    initConfig();

    m_loginDialog    = new LoginDialog;
    m_mainDialog     = new MainDialog;
    m_createRoomDialog = NULL;
    m_joinRoomDialog   = NULL;
    m_meetingDialog    = NULL;

    m_client        = new TcpClientMediator;
    connect( m_client , SIGNAL(SIG_ReadyData(uint,char*,int))
             , this , SLOT( slot_dealData(uint,char*,int)) );

    connect( m_loginDialog , SIGNAL(SIG_close())
             ,this , SLOT(slot_destroy()) );

    connect( m_mainDialog , SIGNAL(SIG_close())
             ,this , SLOT(slot_destroy()) );

    connect( m_loginDialog , SIGNAL(SIG_loginCommit(QString,QString))
             ,this , SLOT(slot_loginCommit(QString,QString)) );

    connect( m_loginDialog , SIGNAL(SIG_registerCommit(QString,QString,QString))
             ,this , SLOT(slot_registerCommit(QString,QString,QString)) );

    // 大厅 → 弹窗
    connect( m_mainDialog , SIGNAL(SIG_createRoom())
             ,this , SLOT(slot_showCreateRoomDialog()) );
    connect( m_mainDialog , SIGNAL(SIG_joinRoom())
             ,this , SLOT(slot_showJoinRoomDialog()) );

    m_client->OpenNet( m_serverIP.toStdString().c_str() );

    // 初始化 UDP 客户端 (音频用)
    m_udpClient = new UdpMediator;
    connect(m_udpClient, SIGNAL(SIG_ReadyData(uint,char*,int)),
            this, SLOT(slot_dealAudioData(uint,char*,int)));
    m_udpClient->OpenNet("0.0.0.0", 0);  // 绑定随机端口

    m_loginDialog->show();

}

CKernel::~CKernel()
{
    //    slot_destroy();
}



void CKernel::slot_destroy()
{
    qDebug() << __func__;

    if( m_loginDialog ){
        m_loginDialog->hide();
        delete m_loginDialog; m_loginDialog = NULL;
    }
    if( m_mainDialog ){
        m_mainDialog->hide();
        delete m_mainDialog; m_mainDialog = NULL;
    }
    if( m_createRoomDialog ){
        delete m_createRoomDialog; m_createRoomDialog = NULL;
    }
    if( m_joinRoomDialog ){
        delete m_joinRoomDialog; m_joinRoomDialog = NULL;
    }
    if( m_meetingDialog ){
        m_meetingDialog->hide();
        delete m_meetingDialog; m_meetingDialog = NULL;
    }
    if( m_client ){
        m_client->CloseNet();
        delete m_client; m_client = NULL;
    }
}

void CKernel::slot_dealData(uint socket, char *buf, int nlen)
{
    //协议映射表
    int type = *(int*)buf;
    if( type >= _DEF_PROTOCOL_BASE && type < _DEF_PROTOCOL_BASE + _DEF_PROTOCOL_COUNT )
    {
        PFUN pf = NetMap(type);
        if( pf )
            (this->*pf)( socket , buf , nlen );
    }

    delete[] buf;
}

void CKernel::slot_loginCommit(QString tel, QString passwordHash)
{
    m_tel = tel;  // 保存手机号，登录成功后传给 MainDialog

    STRU_LOGIN_RQ rq;
    strncpy(rq.tel, tel.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.password, passwordHash.toStdString().c_str(), _MAX_SIZE - 1);

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}

void CKernel::slot_registerCommit(QString tel, QString name, QString passwordHash)
{
    STRU_REGISTER_RQ rq;
    strncpy(rq.tel, tel.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.name, name.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.password, passwordHash.toStdString().c_str(), _MAX_SIZE - 1);

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}

void CKernel::slot_dealLoginRs(uint socket, char *buf, int nlen)
{
    STRU_LOGIN_RS* rs = (STRU_LOGIN_RS*)buf;

    if (rs->result == login_success) {
        m_userid = rs->userid;
        m_name = QString::fromUtf8(rs->name);  // 保存昵称

        m_loginDialog->hide();
        m_mainDialog->setUserInfo(m_name);
        m_mainDialog->show();

        qDebug() << "Login success, userid:" << m_userid << "name:" << m_name;
    } else if (rs->result == password_error) {
        QMessageBox::warning(m_loginDialog, "登录失败", "密码错误");
    } else {
        QMessageBox::warning(m_loginDialog, "登录失败", "用户不存在");
    }
}

void CKernel::slot_dealRegisterRs(uint socket, char *buf, int nlen)
{
    STRU_REGISTER_RS* rs = (STRU_REGISTER_RS*)buf;

    if (rs->result == register_success) {
        QMessageBox::information(m_loginDialog, "注册成功", "注册成功，请登录");
        m_loginDialog->setLoginMode();
    } else {
        QMessageBox::warning(m_loginDialog, "注册失败", "该手机号已被注册");
    }
}

// ========== 房间相关槽函数 ==========

// 打开创建房间弹窗
void CKernel::slot_showCreateRoomDialog()
{
    if (!m_createRoomDialog) {
        m_createRoomDialog = new CreateRoomDialog(m_mainDialog);
        connect(m_createRoomDialog, SIGNAL(SIG_createRoom(QString,QString)),
                this, SLOT(slot_createRoom(QString,QString)));
    }
    m_createRoomDialog->setWindowModality(Qt::WindowModal);
    m_createRoomDialog->show();
}

// 打开加入房间弹窗
void CKernel::slot_showJoinRoomDialog()
{
    if (!m_joinRoomDialog) {
        m_joinRoomDialog = new JoinRoomDialog(m_mainDialog);
        connect(m_joinRoomDialog, SIGNAL(SIG_joinRoom(int,QString,QString)),
                this, SLOT(slot_joinRoom(int,QString,QString)));
    }
    m_joinRoomDialog->exec();
}

// 发送创建房间请求
void CKernel::slot_createRoom(QString roomName, QString password)
{
    STRU_CREATE_ROOM_RQ rq;
    rq.userid = m_userid;
    strncpy(rq.roomName, roomName.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.password, password.toStdString().c_str(), _MAX_SIZE - 1);

    m_mainDialog->setEnabled(false);
    m_client->SendData(0, (char*)&rq, sizeof(rq));
}

// 发送加入房间请求
void CKernel::slot_joinRoom(int roomId, QString password, QString userName)
{
    STRU_JOIN_ROOM_RQ rq;
    rq.userid = m_userid;
    rq.roomId = roomId;
    strncpy(rq.password, password.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.userName, userName.toStdString().c_str(), _MAX_SIZE - 1);

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}

// 处理创建房间响应
void CKernel::slot_dealCreateRoomRs(uint socket, char* buf, int nlen)
{
    m_mainDialog->setEnabled(true);

    STRU_CREATE_ROOM_RS* rs = (STRU_CREATE_ROOM_RS*)buf;

    if (rs->result == create_room_success) {
        if (!m_meetingDialog) {
            m_meetingDialog = new MeetingDialog;
            connect(m_meetingDialog, SIGNAL(SIG_leaveRoom(int,int)),
                    this, SLOT(slot_leaveRoom(int,int)));
        }
        m_meetingDialog->setUserId(m_userid);
        m_meetingDialog->setRoomInfo(rs->roomId, "会议室");
        m_meetingDialog->show();
        slot_startAudio(rs->roomId);
    } else {
        QMessageBox::warning(m_mainDialog, "创建失败", "创建会议失败，请重试");
    }
}

// 处理加入房间响应
void CKernel::slot_dealJoinRoomRs(uint socket, char* buf, int nlen)
{
    STRU_JOIN_ROOM_RS* rs = (STRU_JOIN_ROOM_RS*)buf;

    if (rs->result == join_room_success) {
        if (!m_meetingDialog) {
            m_meetingDialog = new MeetingDialog;
            connect(m_meetingDialog, SIGNAL(SIG_leaveRoom(int,int)),
                    this, SLOT(slot_leaveRoom(int,int)));
        }
        m_meetingDialog->setUserId(m_userid);
        m_meetingDialog->setRoomInfo(rs->roomId, QString(rs->roomName));
        m_meetingDialog->show();
        slot_startAudio(rs->roomId);
    } else if (rs->result == room_password_error) {
        QMessageBox::warning(m_mainDialog, "加入失败", "密码错误");
    } else {
        QMessageBox::warning(m_mainDialog, "加入失败", "会议不存在或已结束");
    }
}

// 处理离开房间响应
void CKernel::slot_dealLeaveRoomRs(uint socket, char* buf, int nlen)
{
    STRU_LEAVE_ROOM_RS* rs = (STRU_LEAVE_ROOM_RS*)buf;

    if (rs->result == leave_room_success && m_meetingDialog) {
        m_meetingDialog->hide();
    }
}

// 发送离开房间请求
void CKernel::slot_leaveRoom(int userid, int roomId)
{
    slot_stopAudio();

    STRU_LEAVE_ROOM_RQ rq;
    rq.userid = userid;
    rq.roomId = roomId;

    m_client->SendData(0, (char*)&rq, sizeof(rq));

    if (m_meetingDialog) {
        m_meetingDialog->hide();
    }
}

void CKernel::slot_clientSendData(uint socket, char *buf, int nlen)
{
    m_client->SendData( socket , buf , nlen );
}

// ========== 音频协议处理 ==========

void CKernel::slot_startAudio(int roomId)
{
    m_currentRoomId = roomId;

    if (!m_audioEngine) {
        m_audioEngine = new AudioEngine(this);
        m_audioEngine->setUdpMediator(m_udpClient);
        m_audioEngine->setRemoteAddr(m_serverIP.toStdString().c_str(), 8001);

        if (!m_audioEngine->init()) {
            QMessageBox::warning(m_meetingDialog, "音频错误", "音频引擎初始化失败");
            return;
        }

        // 连接静音信号
        if (m_meetingDialog) {
            connect(m_meetingDialog, SIGNAL(SIG_muteChanged(bool)),
                    this, SLOT(slot_onMuteChanged(bool)));
            m_meetingDialog->setVolumeAtomic(m_audioEngine->volumeAtomic());
            m_meetingDialog->startAudioTimer();
        }
    }

    // 发送音频注册请求
    STRU_AUDIO_REGISTER_RQ rq;
    rq.userid = m_userid;
    rq.roomId = roomId;
    rq.ssrc = m_audioEngine->ssrc();
    rq.udp_port = 0;

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}

void CKernel::slot_stopAudio()
{
    if (m_currentRoomId > 0 && m_userid > 0) {
        STRU_AUDIO_UNREGISTER_RQ rq;
        rq.userid = m_userid;
        rq.roomId = m_currentRoomId;
        m_client->SendData(0, (char*)&rq, sizeof(rq));
    }

    if (m_meetingDialog) {
        m_meetingDialog->stopAudioTimer();
    }

    if (m_audioEngine) {
        m_audioEngine->shutdown();
        delete m_audioEngine;
        m_audioEngine = nullptr;
    }
    m_currentRoomId = 0;
}

void CKernel::slot_onMuteChanged(bool muted)
{
    if (m_audioEngine) {
        m_audioEngine->setMuted(muted);
    }
}

void CKernel::slot_dealAudioData(uint socket, char* buf, int nlen)
{
    if (m_audioEngine) {
        m_audioEngine->onUdpReceived(buf, nlen);
    }
    delete[] buf;
}

void CKernel::slot_dealAudioRegisterRs(uint socket, char* buf, int nlen)
{
    STRU_AUDIO_REGISTER_RS* rs = (STRU_AUDIO_REGISTER_RS*)buf;
    if (rs->result == audio_register_success) {
        qDebug() << "Audio registered, SFU port:" << rs->sfu_port;
    } else {
        qDebug() << "Audio register failed (SSRC collision)";
    }
}

void CKernel::slot_dealAudioUnregisterRs(uint socket, char* buf, int nlen)
{
    qDebug() << "Audio unregistered";
}

void CKernel::slot_dealRoomMembersSync(uint socket, char* buf, int nlen)
{
    STRU_ROOM_MEMBERS_SYNC* sync = (STRU_ROOM_MEMBERS_SYNC*)buf;

    if (m_audioEngine) {
        m_audioEngine->clearRemoteMembers();

        for (int i = 0; i < sync->count; i++) {
            if (sync->members[i].userid != m_userid) {
                m_audioEngine->addRemoteMember(sync->members[i].ssrc);
            }
        }
    }
}

