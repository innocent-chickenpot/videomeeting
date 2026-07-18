#include "clogic.h"

void CLogic::setNetPackMap()
{
    NetPackMap(_DEF_PACK_REGISTER_RQ)      = &CLogic::RegisterRq;
    NetPackMap(_DEF_PACK_LOGIN_RQ)         = &CLogic::LoginRq;
    NetPackMap(_DEF_PACK_CREATE_ROOM_RQ)   = &CLogic::CreateRoomRq;
    NetPackMap(_DEF_PACK_JOIN_ROOM_RQ)     = &CLogic::JoinRoomRq;
    NetPackMap(_DEF_PACK_LEAVE_ROOM_RQ)    = &CLogic::LeaveRoomRq;
    NetPackMap(_DEF_PACK_AUDIO_REGISTER_RQ)   = &CLogic::AudioRegisterRq;
    NetPackMap(_DEF_PACK_AUDIO_UNREGISTER_RQ) = &CLogic::AudioUnregisterRq;
}

#define _DEF_COUT_FUNC_    cout << "clientfd:"<< clientfd << __func__ << endl;

//注册
void CLogic::RegisterRq(sock_fd clientfd,char* szbuf,int nlen)
{
    _DEF_COUT_FUNC_

    // 解析请求体
    STRU_REGISTER_RQ* rq = (STRU_REGISTER_RQ*)szbuf;

    // 查询手机号是否已存在
    char sql[_DEF_SQLIEN] = {0};
    snprintf(sql, sizeof(sql),
        "SELECT id FROM t_user WHERE tel = '%s'",
        rq->tel);

    list<string> lst;
    m_sql->SelectMysql(sql, 1, lst);

    STRU_REGISTER_RS rs;

    if (lst.size() > 0) {
        // 用户已存在
        rs.result = user_is_exist;
    } else {
        // 插入新用户（密码已经是 SHA-256 哈希值）
        memset(sql, 0, sizeof(sql));
        snprintf(sql, sizeof(sql),
            "INSERT INTO t_user (tel, name, password) VALUES ('%s', '%s', '%s')",
            rq->tel, rq->name, rq->password);

        if (m_sql->UpdataMysql(sql)) {
            rs.result = register_success;
        } else {
            rs.result = user_is_exist; // 数据库错误，保守处理
        }
    }

    SendData(clientfd, (char*)&rs, sizeof(rs));
}

//登录
void CLogic::LoginRq(sock_fd clientfd ,char* szbuf,int nlen)
{
    _DEF_COUT_FUNC_

    // 解析请求体
    STRU_LOGIN_RQ* rq = (STRU_LOGIN_RQ*)szbuf;

    // 查询匹配的手机号和密码，同时取出昵称（密码已是哈希值）
    char sql[_DEF_SQLIEN] = {0};
    snprintf(sql, sizeof(sql),
        "SELECT id, name FROM t_user WHERE tel = '%s' AND password = '%s'",
        rq->tel, rq->password);

    list<string> lst;
    m_sql->SelectMysql(sql, 2, lst);

    STRU_LOGIN_RS rs;

    if (lst.size() >= 2) {
        // 登录成功
        auto it = lst.begin();
        rs.result = login_success;
        rs.userid = atoi(it->c_str());
        ++it;
        strncpy(rs.name, it->c_str(), _MAX_SIZE - 1);
    } else {
        // 判断是用户不存在还是密码错误
        memset(sql, 0, sizeof(sql));
        snprintf(sql, sizeof(sql),
            "SELECT id FROM t_user WHERE tel = '%s'",
            rq->tel);

        list<string> lst2;
        m_sql->SelectMysql(sql, 1, lst2);

        if (lst2.size() > 0) {
            rs.result = password_error;
        } else {
            rs.result = user_not_exist;
        }
        rs.userid = 0;
    }

    SendData(clientfd, (char*)&rs, sizeof(rs));
}

// 生成 9-10 位不重复的房间号
int CLogic::generateRoomId()
{
    int id = 0;
    bool exists = false;
    do {
        int base = 100000000;
        int range = 900000000;
        if (rand() % 2 == 0) {
            base = 1000000000;
            range = 1147483647;
        }
        id = base + rand() % range;
        exists = (m_roomMap.find(id) != m_roomMap.end());
    } while (exists);
    return id;
}

// 创建房间
void CLogic::CreateRoomRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    STRU_CREATE_ROOM_RQ* rq = (STRU_CREATE_ROOM_RQ*)szbuf;

    pthread_mutex_lock(&m_audioMutex);

    int roomId = generateRoomId();

    RoomInfo room;
    room.roomId = roomId;
    strncpy(room.roomName, rq->roomName, _MAX_SIZE - 1);
    strncpy(room.password, rq->password, _MAX_SIZE - 1);
    room.creatorId = rq->userid;

    RoomMember creator;
    creator.userid = rq->userid;
    strncpy(creator.userName, rq->roomName, _MAX_SIZE - 1);
    creator.clientfd = clientfd;
    room.members.push_back(creator);

    m_roomMap[roomId] = room;

    pthread_mutex_unlock(&m_audioMutex);

    printf("Room created: roomId=%d, name=%s, creator=%d\n",
        roomId, rq->roomName, rq->userid);

    STRU_CREATE_ROOM_RS rs;
    rs.result = create_room_success;
    rs.roomId = roomId;

    SendData(clientfd, (char*)&rs, sizeof(rs));
}

// 加入房间
void CLogic::JoinRoomRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    STRU_JOIN_ROOM_RQ* rq = (STRU_JOIN_ROOM_RQ*)szbuf;

    STRU_JOIN_ROOM_RS rs;

    pthread_mutex_lock(&m_audioMutex);

    auto it = m_roomMap.find(rq->roomId);
    if (it == m_roomMap.end()) {
        pthread_mutex_unlock(&m_audioMutex);
        rs.result = room_not_exist;
        rs.roomId = 0;
        memset(rs.roomName, 0, sizeof(rs.roomName));
        SendData(clientfd, (char*)&rs, sizeof(rs));
        return;
    }

    RoomInfo& room = it->second;

    if (strlen(room.password) > 0) {
        if (strcmp(room.password, rq->password) != 0) {
            pthread_mutex_unlock(&m_audioMutex);
            rs.result = room_password_error;
            rs.roomId = 0;
            memset(rs.roomName, 0, sizeof(rs.roomName));
            SendData(clientfd, (char*)&rs, sizeof(rs));
            return;
        }
    }

    RoomMember member;
    member.userid = rq->userid;
    strncpy(member.userName, rq->userName, _MAX_SIZE - 1);
    member.clientfd = clientfd;
    room.members.push_back(member);

    pthread_mutex_unlock(&m_audioMutex);

    printf("User %d joined room %d, total: %zu\n",
        rq->userid, rq->roomId, room.members.size());

    rs.result = join_room_success;
    rs.roomId = room.roomId;
    strncpy(rs.roomName, room.roomName, _MAX_SIZE - 1);

    SendData(clientfd, (char*)&rs, sizeof(rs));
}

// 离开房间
void CLogic::LeaveRoomRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    STRU_LEAVE_ROOM_RQ* rq = (STRU_LEAVE_ROOM_RQ*)szbuf;

    STRU_LEAVE_ROOM_RS rs;

    pthread_mutex_lock(&m_audioMutex);

    auto it = m_roomMap.find(rq->roomId);
    if (it == m_roomMap.end()) {
        pthread_mutex_unlock(&m_audioMutex);
        rs.result = leave_room_success;
        SendData(clientfd, (char*)&rs, sizeof(rs));
        return;
    }

    RoomInfo& room = it->second;

    for (auto memberIt = room.members.begin(); memberIt != room.members.end(); ++memberIt) {
        if (memberIt->userid == rq->userid) {
            // 清理音频状态
            if (memberIt->hasAudio) {
                m_ssrcMap.erase(memberIt->ssrc);
            }
            room.members.erase(memberIt);
            printf("User %d left room %d, remaining: %zu\n",
                rq->userid, rq->roomId, room.members.size());
            break;
        }
    }

    if (room.members.empty()) {
        m_roomMap.erase(it);
        printf("Room %d deleted (empty)\n", rq->roomId);
    }

    pthread_mutex_unlock(&m_audioMutex);

    rs.result = leave_room_success;
    SendData(clientfd, (char*)&rs, sizeof(rs));
}

// 音频注册
void CLogic::AudioRegisterRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    STRU_AUDIO_REGISTER_RQ* rq = (STRU_AUDIO_REGISTER_RQ*)szbuf;

    STRU_AUDIO_REGISTER_RS rs;
    rs.result = audio_register_fail;
    rs.sfu_port = 0;

    // 查找房间和成员
    auto it = m_roomMap.begin();
    RoomInfo* foundRoom = NULL;
    RoomMember* foundMember = NULL;
    for (; it != m_roomMap.end(); ++it) {
        for (auto& m : it->second.members) {
            if (m.userid == rq->userid && m.clientfd == clientfd) {
                foundRoom = &it->second;
                foundMember = &m;
                break;
            }
        }
        if (foundMember) break;
    }

    if (!foundMember) {
        SendData(clientfd, (char*)&rs, sizeof(rs));
        return;
    }

    pthread_mutex_lock(&m_audioMutex);

    // 设置音频参数
    foundMember->ssrc = rq->ssrc;
    foundMember->hasAudio = true;
    memset(&foundMember->udp_addr, 0, sizeof(foundMember->udp_addr));

    // 注册 SSRC 映射
    m_ssrcMap[rq->ssrc] = {foundRoom->roomId, rq->userid};

    // 检查 SSRC 碰撞
    bool collision = false;
    for (auto& m : foundRoom->members) {
        if (m.userid != rq->userid && m.ssrc == rq->ssrc) {
            collision = true;
            break;
        }
    }
    if (collision) {
        m_ssrcMap.erase(rq->ssrc);
        foundMember->ssrc = 0;
        foundMember->hasAudio = false;
        pthread_mutex_unlock(&m_audioMutex);
        SendData(clientfd, (char*)&rs, sizeof(rs));
        return;
    }

    pthread_mutex_unlock(&m_audioMutex);

    rs.result = audio_register_success;
    rs.sfu_port = 8001;
    SendData(clientfd, (char*)&rs, sizeof(rs));

    printf("Audio registered: userid=%d, ssrc=%u, roomId=%d\n",
        rq->userid, rq->ssrc, foundRoom->roomId);

    // 推送成员同步给同房间所有人
    STRU_ROOM_MEMBERS_SYNC sync;
    sync.roomId = foundRoom->roomId;
    sync.count = 0;
    for (auto& m : foundRoom->members) {
        if (m.hasAudio) {
            sync.members[sync.count].userid = m.userid;
            strncpy(sync.members[sync.count].userName, m.userName, _MAX_SIZE - 1);
            sync.members[sync.count].ssrc = m.ssrc;
            sync.count++;
        }
    }

    for (auto& m : foundRoom->members) {
        SendData(m.clientfd, (char*)&sync, sizeof(sync));
    }
}

// 音频注销
void CLogic::AudioUnregisterRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    STRU_AUDIO_UNREGISTER_RQ* rq = (STRU_AUDIO_UNREGISTER_RQ*)szbuf;

    STRU_AUDIO_UNREGISTER_RS rs;
    rs.result = 0;

    auto it = m_roomMap.find(rq->roomId);
    if (it == m_roomMap.end()) {
        SendData(clientfd, (char*)&rs, sizeof(rs));
        return;
    }

    RoomInfo& room = it->second;

    pthread_mutex_lock(&m_audioMutex);

    for (auto& m : room.members) {
        if (m.userid == rq->userid) {
            m_ssrcMap.erase(m.ssrc);
            m.ssrc = 0;
            m.hasAudio = false;
            memset(&m.udp_addr, 0, sizeof(m.udp_addr));
            break;
        }
    }

    pthread_mutex_unlock(&m_audioMutex);

    rs.result = 1;
    SendData(clientfd, (char*)&rs, sizeof(rs));

    printf("Audio unregistered: userid=%d, roomId=%d\n", rq->userid, rq->roomId);

    // 推送更新后的成员列表
    STRU_ROOM_MEMBERS_SYNC sync;
    sync.roomId = rq->roomId;
    sync.count = 0;
    for (auto& m : room.members) {
        if (m.hasAudio) {
            sync.members[sync.count].userid = m.userid;
            strncpy(sync.members[sync.count].userName, m.userName, _MAX_SIZE - 1);
            sync.members[sync.count].ssrc = m.ssrc;
            sync.count++;
        }
    }

    for (auto& m : room.members) {
        SendData(m.clientfd, (char*)&sync, sizeof(sync));
    }
}

// SFU 包转发 — 不解码不混音，原样复制转发
void CLogic::sfuForwardPacket(int udp_fd, char* buf, int nlen, sockaddr_in* from_addr)
{
    pthread_mutex_lock(&m_audioMutex);

    if (nlen < 12) {
        pthread_mutex_unlock(&m_audioMutex);
        return;
    }

    // 解析 RTP 头的 SSRC (大端 → 主机序)
    uint32_t ssrc = 0;
    memcpy(&ssrc, buf + 8, 4);
    ssrc = ntohl(ssrc);

    // 查找 SSRC 对应的房间和用户
    auto ssrit = m_ssrcMap.find(ssrc);
    if (ssrit == m_ssrcMap.end()) {
        pthread_mutex_unlock(&m_audioMutex);
        return;
    }

    int roomId = ssrit->second.first;
    int senderUserid = ssrit->second.second;

    auto roomIt = m_roomMap.find(roomId);
    if (roomIt == m_roomMap.end()) {
        m_ssrcMap.erase(ssrit);
        pthread_mutex_unlock(&m_audioMutex);
        return;
    }

    // 更新发送者的 UDP 地址
    for (auto& m : roomIt->second.members) {
        if (m.userid == senderUserid) {
            m.udp_addr = *from_addr;
            break;
        }
    }

    // 转发给同房间其他已注册音频的成员
    for (auto& member : roomIt->second.members) {
        if (member.userid == senderUserid) continue;
        if (!member.hasAudio) continue;
        if (member.udp_addr.sin_port == 0) continue;

        sendto(udp_fd, buf, nlen, 0,
            (sockaddr*)&member.udp_addr, sizeof(member.udp_addr));
    }

    pthread_mutex_unlock(&m_audioMutex);
}

// TCP 断线时清理该 fd 对应所有房间成员的音频状态
void CLogic::cleanupAudioByFd(sock_fd clientfd)
{
    pthread_mutex_lock(&m_audioMutex);

    for (auto& roomPair : m_roomMap) {
        for (auto& m : roomPair.second.members) {
            if (m.clientfd == clientfd) {
                if (m.hasAudio) {
                    m_ssrcMap.erase(m.ssrc);
                }
                m.ssrc = 0;
                m.hasAudio = false;
            }
        }
    }

    pthread_mutex_unlock(&m_audioMutex);
}
