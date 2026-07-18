#include<TCPKernel.h>
#include "packdef.h"
#include<stdio.h>
#include<sys/time.h>
#include"clogic.h"
#include <netinet/in.h>

using namespace std;

// SFU UDP 接收线程
static void* sfu_recv_thread(void* arg)
{
    CLogic* logic = (CLogic*)arg;
    int udp_fd = logic->m_udp_fd;
    char buf[4096];

    while (1) {
        sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);
        int n = recvfrom(udp_fd, buf, sizeof(buf), 0,
            (sockaddr*)&client_addr, &addr_len);
        if (n > 0) {
            logic->sfuForwardPacket(udp_fd, buf, n, &client_addr);
        } else if (n < 0) {
            if (errno == EINTR) continue;
            break;  // socket 错误，退出
        }
    }
    return NULL;
}

//设置网络协议映射
void TcpKernel::setNetPackMap()
{
    //清空映射
    bzero( m_NetPackMap , sizeof(m_NetPackMap) );

    //协议映射赋值
    m_logic->setNetPackMap();

}


TcpKernel::TcpKernel()
{

}

TcpKernel::~TcpKernel()
{
    if( m_logic ) delete m_logic;
}

TcpKernel *TcpKernel::GetInstance()
{
    static TcpKernel kernel;
    return &kernel;
}

int TcpKernel::Open( int port)
{
    initRand();

    m_sql = new CMysql;
    // 数据库 使用127.0.0.1 地址  用户名root 密码colin123 数据库 wechat 没有的话需要创建 不然报错
    if(  !m_sql->ConnectMysql( _DEF_DB_IP , _DEF_DB_USER, _DEF_DB_PWD, _DEF_DB_NAME )  )
    {
        printf("Conncet Mysql Failed...\n");
        return FALSE;
    }
    else
    {
        printf("MySql Connect Success...\n");
    }

    // 自动创建 t_user 表（如果不存在）
    const char* createTableSQL =
        "CREATE TABLE IF NOT EXISTS t_user ("
        "  id       INT AUTO_INCREMENT PRIMARY KEY,"
        "  tel      VARCHAR(11) NOT NULL UNIQUE,"
        "  name     VARCHAR(40) NOT NULL,"
        "  password VARCHAR(64) NOT NULL"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8";
    if (!m_sql->UpdataMysql((char*)createTableSQL)) {
        printf("Create table t_user Failed...\n");
        return FALSE;
    }
    printf("Table t_user ready...\n");

    //初始网络
    m_tcp = new Block_Epoll_Net;
    bool res = m_tcp->InitNet( port , &TcpKernel::DealData ) ;
    if( !res )
        err_str( "net init fail:" ,-1);

    // 注册 TCP 断线回调 — 清理客户端对应的音频状态
    m_tcp->setDisconnectCallback(&TcpKernel::DealDisconnect);

    m_logic = new CLogic(this);

    // 初始化 SFU UDP socket
    if (m_tcp->InitUdp(8001)) {
        if (m_logic) {
            m_logic->m_udp_fd = m_tcp->getUdpFd();
            pthread_create(&m_udp_thread, NULL, sfu_recv_thread, m_logic);
            printf("SFU forwarding thread started\n");
        }
    } else {
        printf("Warning: SFU UDP init failed\n");
    }

    setNetPackMap();

    return TRUE;
}

void TcpKernel::Close()
{
    m_sql->DisConnect();

}

//随机数初始化
void TcpKernel::initRand()
{
    struct timeval time;
    gettimeofday( &time , NULL);
    srand( time.tv_sec + time.tv_usec );
}

void TcpKernel::DealData(sock_fd clientfd,char *szbuf,int nlen)
{
    PackType type = *(PackType*)szbuf;
    if( (type >= _DEF_PACK_BASE) && ( type < _DEF_PACK_BASE + _DEF_PACK_COUNT) )
    {
        PFUN pf = NetPackMap( type );
        if( pf )
        {
            (TcpKernel::GetInstance()->m_logic->*pf)( clientfd , szbuf , nlen);
        }
    }

    return;
}

void TcpKernel::EventLoop()
{
    printf("event loop\n");
    m_tcp->EventLoop();
}

void TcpKernel::SendData(sock_fd clientfd, char *szbuf, int nlen)
{
    m_tcp->SendData(clientfd , szbuf ,nlen );
}

// 处理客户端 TCP 断线 — 清理该 fd 对应的音频状态
void TcpKernel::DealDisconnect(sock_fd clientfd)
{
    TcpKernel* instance = GetInstance();
    if (instance && instance->m_logic) {
        instance->m_logic->cleanupAudioByFd(clientfd);
    }
}
