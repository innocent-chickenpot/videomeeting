#ifndef CLOGIC_H
#define CLOGIC_H

#include"TCPKernel.h"
#include<vector>
#include<netinet/in.h>   // for sockaddr_in
#include<stdint.h>       // for uint32_t

// 房间成员信息
struct RoomMember {
    int userid;
    char userName[_MAX_SIZE];
    sock_fd clientfd;
    sockaddr_in udp_addr;       // 新增: UDP 地址 (由 recvfrom 自动获取)
    uint32_t ssrc;              // 新增: 音频 RTP SSRC
    bool hasAudio;              // 新增: 是否已注册音频
};

// 房间信息
struct RoomInfo {
    int roomId;
    char roomName[_MAX_SIZE];
    char password[_MAX_SIZE];
    int creatorId;
    std::vector<RoomMember> members;
};

class CLogic
{
public:
    CLogic( TcpKernel* pkernel )
    {
        m_pKernel = pkernel;
        m_sql = pkernel->m_sql;
        m_tcp = pkernel->m_tcp;
        pthread_mutex_init(&m_audioMutex, NULL);
    }
    ~CLogic()
    {
        pthread_mutex_destroy(&m_audioMutex);
    }
public:
    //设置协议映射
    void setNetPackMap();
    /************** 发送数据*********************/
    void SendData( sock_fd clientfd, char*szbuf, int nlen )
    {
        m_pKernel->SendData( clientfd ,szbuf , nlen );
    }
    /************** 网络处理 *********************/
    //注册
    void RegisterRq(sock_fd clientfd, char*szbuf, int nlen);
    //登录
    void LoginRq(sock_fd clientfd, char*szbuf, int nlen);
    //房间操作
    void CreateRoomRq(sock_fd clientfd, char*szbuf, int nlen);
    void JoinRoomRq(sock_fd clientfd, char*szbuf, int nlen);
    void LeaveRoomRq(sock_fd clientfd, char*szbuf, int nlen);

    //音频信令
    void AudioRegisterRq(sock_fd clientfd, char* szbuf, int nlen);
    void AudioUnregisterRq(sock_fd clientfd, char* szbuf, int nlen);

    //SFU 转发
    void sfuForwardPacket(int udp_fd, char* buf, int nlen, sockaddr_in* from_addr);

    // TCP 断线时清理该 fd 对应的音频状态
    void cleanupAudioByFd(sock_fd clientfd);
    /*******************************************/

    // 生成不重复的 9-10 位房间号
    int generateRoomId();

public:
    // 房间映射表: 房间号 → 房间信息
    std::map<int, RoomInfo> m_roomMap;

    // SFU UDP socket
    int m_udp_fd;

    // SSRC 快速查找: ssrc → {roomId, userid}
    std::map<uint32_t, std::pair<int, int>> m_ssrcMap;

    // 互斥锁: 保护 m_roomMap 和 m_ssrcMap 的并发访问 (SFU线程 / epoll线程)
    pthread_mutex_t m_audioMutex;

private:
    TcpKernel* m_pKernel;
    CMysql * m_sql;
    Block_Epoll_Net * m_tcp;
};

#endif // CLOGIC_H
