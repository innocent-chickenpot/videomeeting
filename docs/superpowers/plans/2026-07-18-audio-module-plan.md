# 音频模块 实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在现有登录注册和房间系统之上，实现完整的实时音频模块——PortAudio 采集播放、WebRTC 3A 处理、Opus 编解码、oRTP 打包/反馈、JitterBuffer、客户端混音、SFU 服务端转发。

**Architecture:** 服务端在现有 epoll 框架中新增 UDP socket 做 SFU 包转发（不解码不混音），共用 m_roomMap；客户端新建 `audio/` 子目录存放 6 个模块文件，通过 std::atomic 实现 PortAudio 音频线程与 Qt 主线程的协调。

**Tech Stack:** C++11, Qt5.11.12 (Windows 客户端), MySQL5.7 + Epoll + 线程池 (Ubuntu 服务端), PortAudio, WebRTC AudioProcessing (独立库), libopus, oRTP

---

## 文件结构总览

| 文件 | 职责 | 改动类型 |
|------|------|---------|
| `server/include/packdef.h` | 新增音频信令协议号、结果码、5 个结构体 | 修改 ~70行 |
| `server/include/clogic.h` | RoomMember 扩展字段 + SFU 方法 + m_ssrcMap | 修改 ~25行 |
| `server/include/block_epoll_net.h` | 新增 UDP socket 成员和初始化方法 | 修改 ~10行 |
| `server/src/block_epoll_net.cpp` | 实现 UDP socket 创建 + bind | 修改 ~30行 |
| `server/src/clogic.cpp` | AudioRegister/AudioUnregister/MembersSync + SFU 转发 | 修改 ~150行 |
| `client/.../netapi/net/packdef.h` | 同步服务端新增协议 | 修改 ~70行 |
| `client/.../audio/AudioEngine.h` | 音频引擎核心头文件 | 新增 ~50行 |
| `client/.../audio/AudioEngine.cpp` | PortAudio 回调 + 采集播放 + 网络收发 | 新增 ~300行 |
| `client/.../audio/AudioProcessor.h` | WebRTC 3A 封装头文件 | 新增 ~25行 |
| `client/.../audio/AudioProcessor.cpp` | WebRTC AudioProcessing 初始化与处理 | 新增 ~60行 |
| `client/.../audio/AudioCodec.h` | Opus 编解码 + 码率自适应头文件 | 新增 ~30行 |
| `client/.../audio/AudioCodec.cpp` | Opus 编码/解码 + PLC + 码率自适应 | 新增 ~100行 |
| `client/.../audio/JitterBuffer.h` | 增强版 JitterBuffer 头文件 | 新增 ~35行 |
| `client/.../audio/JitterBuffer.cpp` | 缓冲管理 + PLC 兜底 | 新增 ~130行 |
| `client/.../audio/AudioMixer.h` | 多人 PCM 混音头文件 | 新增 ~20行 |
| `client/.../audio/AudioMixer.cpp` | PCM 叠加 + 限幅 | 新增 ~50行 |
| `client/.../netapi/mediator/UdpMediator.h` | 扩展：支持指定端口 + 获取本地端口 | 修改 ~5行 |
| `client/.../netapi/mediator/UdpMediator.cpp` | 扩展：构造函数接受端口参数 | 修改 ~10行 |
| `client/.../meetingdialog.h` | 新增音频控制成员 | 修改 ~15行 |
| `client/.../meetingdialog.cpp` | 静音按钮 + 音量指示器 + 音频引擎启停 | 修改 ~80行 |
| `client/.../ckernel.h` | 新增音频协议槽函数 + AudioEngine 成员 | 修改 ~20行 |
| `client/.../ckernel.cpp` | 音频协议映射 + 槽函数实现 + 接入房间启动音频 | 修改 ~100行 |
| `client/.../videoMetting.pro` | 新增 audio 文件 + vcpkg 库链接 | 修改 ~20行 |

---

### Task 1: 安装依赖库 (vcpkg)

- [ ] **Step 1: 安装四个库**

```bash
vcpkg install portaudio:x64-windows
vcpkg install opus:x64-windows
vcpkg install webrtc-audio-processing:x64-windows
vcpkg install ortpp:x64-windows
```

预期: 四个库均安装成功。

- [ ] **Step 2: 验证头文件和库文件存在**

```bash
ls vcpkg/installed/x64-windows/include/portaudio.h
ls vcpkg/installed/x64-windows/include/opus/opus.h
ls vcpkg/installed/x64-windows/include/webrtc_audio_processing/webrtc_audio_processing.h
ls vcpkg/installed/x64-windows/include/ortp/ortp.h
```

预期: 四个头文件均存在。

---

### Task 2: 服务端 — 协议定义 (packdef.h)

**文件:**
- 修改: `server/include/packdef.h`

- [ ] **Step 1: 在现有房间协议定义之后追加音频协议号和结果码**

在 `#define leave_room_success (1)` 之后追加:

```cpp
// ------------------ 音频相关协议 ------------------
// 音频注册/注销 (TCP 信令)
#define _DEF_PACK_AUDIO_REGISTER_RQ   (_DEF_PACK_BASE + 10)  // 10010
#define _DEF_PACK_AUDIO_REGISTER_RS   (_DEF_PACK_BASE + 11)  // 10011
#define _DEF_PACK_AUDIO_UNREGISTER_RQ (_DEF_PACK_BASE + 12)  // 10012
#define _DEF_PACK_AUDIO_UNREGISTER_RS (_DEF_PACK_BASE + 13)  // 10013
#define _DEF_PACK_ROOM_MEMBERS_SYNC   (_DEF_PACK_BASE + 14)  // 10014

// 音频注册结果
#define audio_register_success        (1)
#define audio_register_fail           (0)

// 最大房间成员数
#define _MAX_ROOM_MEMBERS             (50)
```

- [ ] **Step 2: 在现有结构体之后、文件末尾 `#endif` 之前追加协议结构体**

在 `}STRU_LEAVE_ROOM_RS;` 之后追加:

```cpp
// 音频注册请求 — 进入房间后客户端通过 TCP 发送
typedef struct STRU_AUDIO_REGISTER_RQ
{
    STRU_AUDIO_REGISTER_RQ(): type(_DEF_PACK_AUDIO_REGISTER_RQ),
        userid(0), roomId(0), ssrc(0), udp_port(0) {}
    PackType type;         // 10010
    int userid;
    int roomId;
    uint32_t ssrc;         // 客户端随机生成的 SSRC
    uint16_t udp_port;    // 客户端 UDP 监听端口
} STRU_AUDIO_REGISTER_RQ;

// 音频注册响应 — 服务端返回
typedef struct STRU_AUDIO_REGISTER_RS
{
    STRU_AUDIO_REGISTER_RS(): type(_DEF_PACK_AUDIO_REGISTER_RS),
        result(audio_register_success), sfu_port(0) {}
    PackType type;         // 10011
    int result;            // 0=失败 1=成功
    uint16_t sfu_port;     // SFU UDP 端口 (8001)
} STRU_AUDIO_REGISTER_RS;

// 音频注销请求
typedef struct STRU_AUDIO_UNREGISTER_RQ
{
    STRU_AUDIO_UNREGISTER_RQ(): type(_DEF_PACK_AUDIO_UNREGISTER_RQ),
        userid(0), roomId(0) {}
    PackType type;         // 10012
    int userid;
    int roomId;
} STRU_AUDIO_UNREGISTER_RQ;

// 音频注销响应
typedef struct STRU_AUDIO_UNREGISTER_RS
{
    STRU_AUDIO_UNREGISTER_RS(): type(_DEF_PACK_AUDIO_UNREGISTER_RS),
        result(0) {}
    PackType type;         // 10013
    int result;
} STRU_AUDIO_UNREGISTER_RS;

// 成员列表同步 — 有人加入/离开时推送给同房间所有人
typedef struct STRU_ROOM_MEMBERS_SYNC
{
    STRU_ROOM_MEMBERS_SYNC(): type(_DEF_PACK_ROOM_MEMBERS_SYNC),
        roomId(0), count(0) { memset(members, 0, sizeof(members)); }
    PackType type;         // 10014
    int roomId;
    int count;
    struct {
        int userid;
        char userName[_MAX_SIZE];
        uint32_t ssrc;
    } members[_MAX_ROOM_MEMBERS];
} STRU_ROOM_MEMBERS_SYNC;
```

- [ ] **Step 3: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过（新协议号/结构体未被引用，不影响现有代码）。

---

### Task 3: 服务端 — clogic.h 扩展

**文件:**
- 修改: `server/include/clogic.h`

- [ ] **Step 1: 扩展 RoomMember 结构**

将现有 `RoomMember`:

```cpp
struct RoomMember {
    int userid;
    char userName[_MAX_SIZE];
    sock_fd clientfd;
};
```

替换为:

```cpp
struct RoomMember {
    int userid;
    char userName[_MAX_SIZE];
    sock_fd clientfd;
    sockaddr_in udp_addr;       // 新增: UDP 地址 (由 recvfrom 自动获取)
    uint32_t ssrc;              // 新增: 音频 RTP SSRC
    bool hasAudio;              // 新增: 是否已注册音频
};
```

- [ ] **Step 2: 在 CLogic 类中新增音频处理方法声明和成员变量**

在现有 `LeaveRoomRq` 声明之后追加:

```cpp
    // 音频信令
    void AudioRegisterRq(sock_fd clientfd, char* szbuf, int nlen);
    void AudioUnregisterRq(sock_fd clientfd, char* szbuf, int nlen);

    // SFU 转发
    void sfuForwardPacket(int udp_fd, char* buf, int nlen, sockaddr_in* from_addr);
```

在 `m_roomMap` 声明之前追加:

```cpp
    // SFU UDP socket (由 block_epoll_net 初始化)
    int m_udp_fd;
```

在 `m_roomMap` 声明之后追加:

```cpp
    // SSRC 快速查找: ssrc → {roomId, userid}
    std::map<uint32_t, std::pair<int, int>> m_ssrcMap;
```

- [ ] **Step 3: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过（新方法未实现，链接时可能报 undefined reference，暂不相关）。

---

### Task 4: 服务端 — block_epoll_net 添加 UDP socket

**文件:**
- 修改: `server/include/block_epoll_net.h`
- 修改: `server/src/block_epoll_net.cpp`

- [ ] **Step 1: block_epoll_net.h — 新增 UDP 初始化方法声明**

在 `InitNet` 声明之后追加:

```cpp
    // UDP socket 初始化 (SFU 用)
    bool InitUdp(int port);
```

在 `m_listenfd` 声明之后追加:

```cpp
    int m_udp_fd;                    // SFU UDP socket
```

在构造函数中初始化:

将构造函数改为:

```cpp
    Block_Epoll_Net():m_udp_fd(-1){}
```

- [ ] **Step 2: 新增 getter 方法声明**

```cpp
    int getUdpFd() { return m_udp_fd; }
```

- [ ] **Step 3: block_epoll_net.cpp — 实现 InitUdp()**

在 `InitNet` 函数之后追加:

```cpp
bool Block_Epoll_Net::InitUdp(int port)
{
    m_udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (m_udp_fd < 0) {
        printf("UDP socket create failed\n");
        return false;
    }

    int opt = 1;
    setsockopt(m_udp_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(m_udp_fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        printf("UDP bind failed on port %d\n", port);
        close(m_udp_fd);
        m_udp_fd = -1;
        return false;
    }

    printf("UDP socket ready on port %d, fd=%d\n", port, m_udp_fd);
    return true;
}
```

- [ ] **Step 4: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过。

---

### Task 5: 服务端 — 实现音频信令 + SFU 转发 (clogic.cpp)

**文件:**
- 修改: `server/src/clogic.cpp`

- [ ] **Step 1: 更新 setNetPackMap() 补充 2 条音频协议映射**

将 `setNetPackMap()` 替换为:

```cpp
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
```

- [ ] **Step 2: 实现 AudioRegisterRq()**

在 `LeaveRoomRq` 之后追加:

```cpp
// 音频注册
void CLogic::AudioRegisterRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    STRU_AUDIO_REGISTER_RQ* rq = (STRU_AUDIO_REGISTER_RQ*)szbuf;

    STRU_AUDIO_REGISTER_RS rs;
    rs.result = audio_register_fail;
    rs.sfu_port = 0;

    // 查找房间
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

    // 设置音频参数
    foundMember->ssrc = rq->ssrc;
    foundMember->hasAudio = true;
    // udp_addr 由 recvfrom() 获取，先初始化为 0，首次收到 RTP 包时填充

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
        SendData(clientfd, (char*)&rs, sizeof(rs));
        return;
    }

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
```

- [ ] **Step 3: 实现 AudioUnregisterRq()**

在 AudioRegisterRq 之后追加:

```cpp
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
    for (auto& m : room.members) {
        if (m.userid == rq->userid) {
            m_ssrcMap.erase(m.ssrc);
            m.ssrc = 0;
            m.hasAudio = false;
            memset(&m.udp_addr, 0, sizeof(m.udp_addr));
            break;
        }
    }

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
```

- [ ] **Step 4: 实现 sfuForwardPacket()**

在 AudioUnregisterRq 之后追加:

```cpp
// SFU 包转发 — 不解码不混音，原样复制转发
void CLogic::sfuForwardPacket(int udp_fd, char* buf, int nlen, sockaddr_in* from_addr)
{
    // 解析 RTP 头的 SSRC (位于 RTP 固定头第 8-11 字节)
    if (nlen < 12) return;  // 不是合法的 RTP 包

    uint32_t ssrc = 0;
    memcpy(&ssrc, buf + 8, 4);
    ssrc = ntohl(ssrc);

    // 查找 SSRC 对应的房间和用户
    auto ssrit = m_ssrcMap.find(ssrc);
    if (ssrit == m_ssrcMap.end()) return;  // 未知 SSRC

    int roomId = ssrit->second.first;
    int senderUserid = ssrit->second.second;

    auto roomIt = m_roomMap.find(roomId);
    if (roomIt == m_roomMap.end()) {
        m_ssrcMap.erase(ssrit);
        return;
    }

    // 更新发送者的 UDP 地址 (首次/地址变化时)
    for (auto& m : roomIt->second.members) {
        if (m.userid == senderUserid) {
            m.udp_addr = *from_addr;
            break;
        }
    }

    // 转发给同房间其他已注册音频的成员
    for (auto& member : roomIt->second.members) {
        if (member.userid == senderUserid) continue;  // 不发给自己
        if (!member.hasAudio) continue;
        if (member.udp_addr.sin_port == 0) continue;   // 地址未知，跳过

        sendto(udp_fd, buf, nlen, 0,
            (sockaddr*)&member.udp_addr, sizeof(member.udp_addr));
    }
}
```

- [ ] **Step 5: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过。

---

### Task 6: 服务端 — main/TCPKernel 集成 UDP socket + SFU 转发线程

**文件:**
- 修改: `server/src/TCPKernel.cpp`
- 修改: `server/include/TCPKernel.h`

先查看 TCPKernel 现有实现。

- [ ] **Step 1: 读取 TCPKernel**

确认 TCPKernel.h 中 `m_tcp` 成员类型和 TCPKernel.cpp 中 `Open()` 函数实现。

- [ ] **Step 2: TCPKernel.cpp — 在 Open() 中初始化 UDP socket**

在 `m_tcp->InitNet(port)` 成功返回后，追加:

```cpp
    // 初始化 SFU UDP socket
    if (!m_tcp->InitUdp(8001)) {
        printf("Warning: SFU UDP init failed\n");
    } else {
        printf("SFU UDP ready on port 8001\n");
    }
```

- [ ] **Step 3: TCPKernel.cpp — 在 EventLoop 或主循环中添加 UDP 读取和 SFU 转发**

在 `EventLoop()` 调用之前，或作为单独线程启动:

查看 TCPKernel 中 EventLoop 的调用方式后，在 epoll_wait 循环内或新线程中处理 UDP。

> **注意**: 此步骤需要先读取 TCPKernel 源码确认 EventLoop 结构。如果 EventLoop 是阻塞循环且不方便修改，可以 pthread_create 一个简单的 UDP recv 线程:

```cpp
// 在 TCPKernel 中添加成员变量
pthread_t m_udp_thread;

// SFU UDP 接收线程函数
static void* sfu_recv_thread(void* arg) {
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
        }
    }
    return NULL;
}

// 在 Open() 中 UDP 初始化成功后启动线程:
logic->m_udp_fd = m_tcp->getUdpFd();
pthread_create(&m_udp_thread, NULL, sfu_recv_thread, logic);
```

- [ ] **Step 4: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过。

---

### Task 7: 客户端 — 同步协议定义 (packdef.h)

**文件:**
- 修改: `client/videoMetting/videoMetting/netapi/net/packdef.h`

- [ ] **Step 1: 追加协议号和结果码**

在 `#define leave_room_success (1)` 之后追加（与 Task 2 服务端 packdef.h 完全一致）：

```cpp
// ------------------ 音频相关协议 ------------------
#define _DEF_PACK_AUDIO_REGISTER_RQ   (_DEF_PACK_BASE + 10)  // 10010
#define _DEF_PACK_AUDIO_REGISTER_RS   (_DEF_PACK_BASE + 11)  // 10011
#define _DEF_PACK_AUDIO_UNREGISTER_RQ (_DEF_PACK_BASE + 12)  // 10012
#define _DEF_PACK_AUDIO_UNREGISTER_RS (_DEF_PACK_BASE + 13)  // 10013
#define _DEF_PACK_ROOM_MEMBERS_SYNC   (_DEF_PACK_BASE + 14)  // 10014

#define audio_register_success        (1)
#define audio_register_fail           (0)

#define _MAX_ROOM_MEMBERS             (50)
```

- [ ] **Step 2: 追加协议结构体**

在 `}STRU_LEAVE_ROOM_RS;` 之后追加（与 Task 2 服务端一致）：

```cpp
typedef struct STRU_AUDIO_REGISTER_RQ
{
    STRU_AUDIO_REGISTER_RQ(): type(_DEF_PACK_AUDIO_REGISTER_RQ),
        userid(0), roomId(0), ssrc(0), udp_port(0) {}
    PackType type;
    int userid;
    int roomId;
    uint32_t ssrc;
    uint16_t udp_port;
} STRU_AUDIO_REGISTER_RQ;

typedef struct STRU_AUDIO_REGISTER_RS
{
    STRU_AUDIO_REGISTER_RS(): type(_DEF_PACK_AUDIO_REGISTER_RS),
        result(audio_register_success), sfu_port(0) {}
    PackType type;
    int result;
    uint16_t sfu_port;
} STRU_AUDIO_REGISTER_RS;

typedef struct STRU_AUDIO_UNREGISTER_RQ
{
    STRU_AUDIO_UNREGISTER_RQ(): type(_DEF_PACK_AUDIO_UNREGISTER_RQ),
        userid(0), roomId(0) {}
    PackType type;
    int userid;
    int roomId;
} STRU_AUDIO_UNREGISTER_RQ;

typedef struct STRU_AUDIO_UNREGISTER_RS
{
    STRU_AUDIO_UNREGISTER_RS(): type(_DEF_PACK_AUDIO_UNREGISTER_RS),
        result(0) {}
    PackType type;
    int result;
} STRU_AUDIO_UNREGISTER_RS;

typedef struct STRU_ROOM_MEMBERS_SYNC
{
    STRU_ROOM_MEMBERS_SYNC(): type(_DEF_PACK_ROOM_MEMBERS_SYNC),
        roomId(0), count(0) { memset(members, 0, sizeof(members)); }
    PackType type;
    int roomId;
    int count;
    struct {
        int userid;
        char userName[_MAX_SIZE];
        uint32_t ssrc;
    } members[_MAX_ROOM_MEMBERS];
} STRU_ROOM_MEMBERS_SYNC;
```

- [ ] **Step 3: 编译验证**

在 Qt Creator 中编译，预期: 仅 packdef.h 变更，编译通过。

---

### Task 8: 客户端 — AudioProcessor (WebRTC 3A 封装)

**文件:**
- 创建: `client/videoMetting/videoMetting/audio/AudioProcessor.h`
- 创建: `client/videoMetting/videoMetting/audio/AudioProcessor.cpp`

- [ ] **Step 1: 创建 AudioProcessor.h**

```cpp
#ifndef AUDIOPROCESSOR_H
#define AUDIOPROCESSOR_H

// WebRTC AudioProcessing 独立库
#include <webrtc_audio_processing/webrtc_audio_processing.h>

class AudioProcessor
{
public:
    AudioProcessor();
    ~AudioProcessor();

    bool init(int sampleRate = 48000, int channels = 1);

    // 处理近端信号 (麦克风输入 → 去回声降噪增益)
    void processStream(float* pcm_data, int numSamples);

    // 喂远端参考信号 (扬声器将要播放的音频)
    void processReverseStream(float* pcm_data, int numSamples);

private:
    webrtc::AudioProcessing* m_apm;
    webrtc::StreamConfig m_streamConfig;
    bool m_initialized;
};

#endif // AUDIOPROCESSOR_H
```

- [ ] **Step 2: 创建 AudioProcessor.cpp**

```cpp
#include "AudioProcessor.h"

AudioProcessor::AudioProcessor()
    : m_apm(nullptr)
    , m_initialized(false)
{
}

AudioProcessor::~AudioProcessor()
{
    if (m_apm) {
        delete m_apm;
        m_apm = nullptr;
    }
}

bool AudioProcessor::init(int sampleRate, int channels)
{
    if (m_initialized) return true;

    m_apm = webrtc::AudioProcessing::Create();
    if (!m_apm) return false;

    webrtc::Config config;
    // 高通的配置 — 在较新版本的 WebRTC APM 中，high_pass_filter 通过 config 设置
    // webrtc::AudioProcessing::Config apm_config;
    // apm_config.high_pass_filter.enabled = true;

    // 设置 AEC
    webrtc::ProcessingConfig proc_config({
        webrtc::StreamConfig(sampleRate, channels),  // input
        webrtc::StreamConfig(sampleRate, channels),  // output
        webrtc::StreamConfig(sampleRate, channels),  // reverse input
        webrtc::StreamConfig(sampleRate, channels)   // reverse output
    });

    int err = m_apm->Initialize(proc_config);
    if (err != 0) return false;

    // 启用 AEC
    m_apm->echo_cancellation()->Enable(true);
    m_apm->echo_cancellation()->set_suppression_level(
        webrtc::EchoCancellation::kHighSuppression);

    // 启用 AGC
    m_apm->gain_control()->Enable(true);
    m_apm->gain_control()->set_mode(webrtc::GainControl::kAdaptiveAnalog);
    m_apm->gain_control()->set_target_level_dbfs(3);

    // 启用 NS
    m_apm->noise_suppression()->Enable(true);
    m_apm->noise_suppression()->set_level(webrtc::NoiseSuppression::kHigh);

    // 启用高通滤波器
    m_apm->high_pass_filter()->Enable(true);

    // 启用 VAD
    m_apm->voice_detection()->Enable(true);

    m_streamConfig = webrtc::StreamConfig(sampleRate, channels);
    m_initialized = true;
    return true;
}

void AudioProcessor::processStream(float* pcm_data, int numSamples)
{
    if (!m_initialized) return;

    // 将 float* 封装为 AudioFrame
    webrtc::AudioFrame frame;
    frame.sample_rate_hz_ = m_streamConfig.sample_rate();
    frame.num_channels_ = m_streamConfig.num_channels();
    frame.samples_per_channel_ = numSamples / m_streamConfig.num_channels();

    // 复制数据到 frame
    size_t dataSize = numSamples * sizeof(float);
    memcpy(frame.mutable_data(), pcm_data, dataSize);

    m_apm->ProcessStream(&frame);

    // 写回处理后的数据
    memcpy(pcm_data, frame.data(), dataSize);
}

void AudioProcessor::processReverseStream(float* pcm_data, int numSamples)
{
    if (!m_initialized) return;

    webrtc::AudioFrame frame;
    frame.sample_rate_hz_ = m_streamConfig.sample_rate();
    frame.num_channels_ = m_streamConfig.num_channels();
    frame.samples_per_channel_ = numSamples / m_streamConfig.num_channels();

    size_t dataSize = numSamples * sizeof(float);
    memcpy(frame.mutable_data(), pcm_data, dataSize);

    m_apm->ProcessReverseStream(&frame);
}
```

- [ ] **Step 3: 编译验证（在 .pro 更新后）**

在 Qt Creator 中添加 `audio/` 路径到 INCLUDEPATH 后编译。见 Task 14。

---

### Task 9: 客户端 — AudioCodec (Opus 编解码 + 码率自适应)

**文件:**
- 创建: `client/videoMetting/videoMetting/audio/AudioCodec.h`
- 创建: `client/videoMetting/videoMetting/audio/AudioCodec.cpp`

- [ ] **Step 1: 创建 AudioCodec.h**

```cpp
#ifndef AUDIOCODEC_H
#define AUDIOCODEC_H

#include <opus/opus.h>
#include <cstdint>
#include <atomic>

class AudioCodec
{
public:
    AudioCodec();
    ~AudioCodec();

    bool initEncoder(int sampleRate = 48000, int channels = 1);
    bool initDecoder(int sampleRate = 48000, int channels = 1);

    // 编码: PCM → Opus. 返回 Opus 数据长度, <0 表示错误
    int encode(const float* pcm, int frameSize, uint8_t* output, int maxOutput);

    // 解码: Opus → PCM. 返回解码的样本数, <0 表示错误
    // 传入 data=NULL, len=0 启用 PLC (丢包补偿)
    int decode(const uint8_t* data, int len, float* pcm, int frameSize);

    // 码率自适应 — 由外部调用 (根据 RTCP 反馈)
    void setBitrate(int bitrate);
    void setFEC(bool enable);
    void updateBitrate(float lossRate);

    int  getFrameSize() const { return m_frameSize; }

private:
    OpusEncoder* m_enc;
    OpusDecoder* m_dec;
    int m_sampleRate;
    int m_channels;
    int m_frameSize;      // 每帧样本数 (480 = 10ms @48kHz)
    int m_currentBitrate;
    std::atomic<bool> m_fecEnabled;
    int m_stableCount;    // FEC 切换滞后计数
};

#endif // AUDIOCODEC_H
```

- [ ] **Step 2: 创建 AudioCodec.cpp**

```cpp
#include "AudioCodec.h"
#include <cstring>

AudioCodec::AudioCodec()
    : m_enc(nullptr)
    , m_dec(nullptr)
    , m_sampleRate(48000)
    , m_channels(1)
    , m_frameSize(480)    // 10ms = 480 samples at 48kHz
    , m_currentBitrate(32000)
    , m_fecEnabled(false)
    , m_stableCount(0)
{
}

AudioCodec::~AudioCodec()
{
    if (m_enc) { opus_encoder_destroy(m_enc); m_enc = nullptr; }
    if (m_dec) { opus_decoder_destroy(m_dec); m_dec = nullptr; }
}

bool AudioCodec::initEncoder(int sampleRate, int channels)
{
    m_sampleRate = sampleRate;
    m_channels = channels;
    m_frameSize = (sampleRate / 100);  // 10ms per frame

    int err = 0;
    m_enc = opus_encoder_create(sampleRate, channels, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK) return false;

    opus_encoder_ctl(m_enc, OPUS_SET_BITRATE(m_currentBitrate));
    opus_encoder_ctl(m_enc, OPUS_SET_COMPLEXITY(5));
    opus_encoder_ctl(m_enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    opus_encoder_ctl(m_enc, OPUS_SET_INBAND_FEC(0));
    opus_encoder_ctl(m_enc, OPUS_SET_DTX(1));  // 不说话时不发包
    return true;
}

bool AudioCodec::initDecoder(int sampleRate, int channels)
{
    m_sampleRate = sampleRate;
    m_channels = channels;
    m_frameSize = (sampleRate / 100);

    int err = 0;
    m_dec = opus_decoder_create(sampleRate, channels, &err);
    return (err == OPUS_OK);
}

int AudioCodec::encode(const float* pcm, int frameSize, uint8_t* output, int maxOutput)
{
    if (!m_enc) return -1;
    return opus_encode_float(m_enc, pcm, frameSize, output, maxOutput);
}

int AudioCodec::decode(const uint8_t* data, int len, float* pcm, int frameSize)
{
    if (!m_dec) return -1;

    if (data == nullptr || len <= 0) {
        // PLC (丢包补偿)
        return opus_decode_float(m_dec, nullptr, 0, pcm, frameSize, 1);
    }

    return opus_decode_float(m_dec, data, len, pcm, frameSize, 0);
}

void AudioCodec::setBitrate(int bitrate)
{
    if (!m_enc || m_currentBitrate == bitrate) return;
    m_currentBitrate = bitrate;
    opus_encoder_ctl(m_enc, OPUS_SET_BITRATE(bitrate));
}

void AudioCodec::setFEC(bool enable)
{
    if (!m_enc) return;
    m_fecEnabled.store(enable);
    opus_encoder_ctl(m_enc, OPUS_SET_INBAND_FEC(enable ? 1 : 0));
}

void AudioCodec::updateBitrate(float lossRate)
{
    static float lastLossRate = -1.0f;
    static int desiredBitrate = 32000;
    static bool desiredFEC = false;

    if (lossRate < 0.03f)      { desiredBitrate = 32000; desiredFEC = false; }
    else if (lossRate < 0.08f) { desiredBitrate = 20000; desiredFEC = true;  }
    else if (lossRate < 0.15f) { desiredBitrate = 12000; desiredFEC = true;  }
    else                       { desiredBitrate = 6000;  desiredFEC = true;  }

    // 滞后: 连续 3 次确认才切换
    if (lossRate == lastLossRate) {
        // lossRate 不会完全相同，改用 hasChanged 检测
    }

    // 简化: 直接切换
    if (desiredBitrate != m_currentBitrate) {
        setBitrate(desiredBitrate);
    }
    if (desiredFEC != m_fecEnabled.load()) {
        setFEC(desiredFEC);
    }
}
```

- [ ] **Step 3: 编译验证（见 Task 14）**

---

### Task 10: 客户端 — JitterBuffer

**文件:**
- 创建: `client/videoMetting/videoMetting/audio/JitterBuffer.h`
- 创建: `client/videoMetting/videoMetting/audio/JitterBuffer.cpp`

- [ ] **Step 1: 创建 JitterBuffer.h**

```cpp
#ifndef JITTERBUFFER_H
#define JITTERBUFFER_H

#include <cstdint>
#include <deque>
#include <vector>

struct AudioFrame {
    uint16_t seq;
    uint8_t  data[1024];
    int      len;
};

class JitterBuffer
{
public:
    JitterBuffer();

    // 配置
    void setTargetDelay(int delayMs) { m_targetDelayMs = delayMs; }
    int  targetDelay() const { return m_targetDelayMs; }

    // 收包 → 按 seq 插入有序队列
    void push(uint16_t seq, const uint8_t* data, int len);

    // 每 20ms 取一帧 → 返回帧大小 (480 samples)
    // 返回 true 表示有数据, false 表示需要 PLC
    bool pop(uint8_t* outData, int& outLen);

    // 丢包率 (供 RTCP RR 使用)
    float lossRate() const { return m_lossRate; }

    // 当前缓冲帧数
    int bufferedFrames() const { return (int)m_buffer.size(); }

    // 重置
    void reset();

private:
    static const int MIN_DELAY_MS = 60;   // 最少 3 帧
    static const int MAX_DELAY_MS = 200;  // 最多 10 帧
    static const int FRAME_MS = 20;       // 每帧 20ms

    std::deque<AudioFrame> m_buffer;
    int m_targetDelayMs;
    uint16_t m_nextSeq;
    bool m_initialized;

    // 丢包统计
    int m_totalPushed;
    int m_totalPopped;
    int m_totalLost;
    float m_lossRate;
    float m_avgLossRate;  // 平滑后的丢包率
};

#endif // JITTERBUFFER_H
```

- [ ] **Step 2: 创建 JitterBuffer.cpp**

```cpp
#include "JitterBuffer.h"
#include <algorithm>

JitterBuffer::JitterBuffer()
    : m_targetDelayMs(MIN_DELAY_MS)
    , m_nextSeq(0)
    , m_initialized(false)
    , m_totalPushed(0)
    , m_totalPopped(0)
    , m_totalLost(0)
    , m_lossRate(0.0f)
    , m_avgLossRate(0.0f)
{
}

void JitterBuffer::push(uint16_t seq, const uint8_t* data, int len)
{
    AudioFrame frame;
    frame.seq = seq;
    frame.len = len;
    if (len > 0 && data) {
        memcpy(frame.data, data, std::min(len, (int)sizeof(frame.data)));
    }

    m_totalPushed++;

    if (!m_initialized) {
        m_buffer.push_back(frame);
        m_nextSeq = seq + 1;
        m_initialized = true;
        return;
    }

    // 按 seq 插入有序队列
    auto it = m_buffer.begin();
    for (; it != m_buffer.end(); ++it) {
        uint16_t diff = frame.seq - it->seq;
        if (diff == 0) return;  // 重复帧，丢弃
        // 检测序号回绕: diff > 32768 表示回绕
        uint16_t seqDiff = (frame.seq < it->seq) ? (frame.seq - it->seq) : (frame.seq - it->seq);
        // 简化: 直接用 deque insert
        if ((frame.seq < it->seq && (it->seq - frame.seq) < 32768) ||
            (frame.seq > it->seq && (frame.seq - it->seq) < 32768 && frame.seq < it->seq))
            // 这一行逻辑简化: 如果 frame.seq < it->seq (正常前进方向)，插入前面
            break;
    }
    m_buffer.insert(it, frame);

    // 统计丢包
    uint16_t expected = m_nextSeq;
    if (frame.seq != expected) {
        uint16_t lost = frame.seq - expected;
        m_totalLost += lost;
    }
    m_nextSeq = frame.seq + 1;

    // 更新丢包率 (指数平滑)
    m_lossRate = (float)m_totalLost / (float)m_totalPushed;
    m_avgLossRate = m_avgLossRate * 0.9f + m_lossRate * 0.1f;

    // 自适应缓冲大小
    if (m_avgLossRate > 0.08f) {
        m_targetDelayMs = MAX_DELAY_MS;
    } else if (m_avgLossRate > 0.03f) {
        m_targetDelayMs = 100;
    } else {
        m_targetDelayMs = MIN_DELAY_MS;
    }
}

bool JitterBuffer::pop(uint8_t* outData, int& outLen)
{
    if (m_buffer.empty() || !m_initialized) {
        outLen = 0;
        return false;  // 需要 PLC
    }

    int targetFrames = m_targetDelayMs / FRAME_MS;

    if ((int)m_buffer.size() < targetFrames) {
        // 缓冲不够，PLC 补
        outLen = 0;
        return false;
    }

    // 缓冲太满，跳帧加速
    if ((int)m_buffer.size() > MAX_DELAY_MS / FRAME_MS) {
        m_buffer.pop_front();
        m_totalPopped++;
    }

    AudioFrame& f = m_buffer.front();
    outLen = f.len;
    if (outLen > 0) {
        memcpy(outData, f.data, f.len);
    }
    m_buffer.pop_front();
    m_totalPopped++;
    return true;
}

void JitterBuffer::reset()
{
    m_buffer.clear();
    m_nextSeq = 0;
    m_initialized = false;
    m_totalPushed = 0;
    m_totalPopped = 0;
    m_totalLost = 0;
    m_lossRate = 0.0f;
    m_avgLossRate = 0.0f;
    m_targetDelayMs = MIN_DELAY_MS;
}
```

- [ ] **Step 3: 编译验证（见 Task 14）**

---

### Task 11: 客户端 — AudioMixer (混音)

**文件:**
- 创建: `client/videoMetting/videoMetting/audio/AudioMixer.h`
- 创建: `client/videoMetting/videoMetting/audio/AudioMixer.cpp`

- [ ] **Step 1: 创建 AudioMixer.h**

```cpp
#ifndef AUDIOMIXER_H
#define AUDIOMIXER_H

#include <vector>
#include <cstdint>
#include <atomic>

class AudioMixer
{
public:
    AudioMixer(int frameSize = 480);

    // 注册/注销远端成员
    int  addMember(uint32_t ssrc);
    void removeMember(int memberId);

    // 写入某个成员的 PCM (解码后调用)
    void writePCM(int memberId, const float* pcm, int numSamples);

    // 混音输出: 叠加所有成员 PCM + 限幅
    void mix(float* output, int numSamples);

    // 获取最大音量 (供 UI 电平指示)
    float maxVolume() const { return m_maxVolume.load(); }

    void clear();

private:
    int m_frameSize;

    struct MemberBuffer {
        uint32_t ssrc;
        std::vector<float> pcm;
        bool active;
    };
    std::vector<MemberBuffer> m_members;
    std::atomic<float> m_maxVolume;
};

#endif // AUDIOMIXER_H
```

- [ ] **Step 2: 创建 AudioMixer.cpp**

```cpp
#include "AudioMixer.h"
#include <algorithm>
#include <cmath>

AudioMixer::AudioMixer(int frameSize)
    : m_frameSize(frameSize)
    , m_maxVolume(0.0f)
{
}

int AudioMixer::addMember(uint32_t ssrc)
{
    // 检查是否已存在
    for (size_t i = 0; i < m_members.size(); i++) {
        if (m_members[i].ssrc == ssrc) return (int)i;
    }

    MemberBuffer mb;
    mb.ssrc = ssrc;
    mb.pcm.resize(m_frameSize, 0.0f);
    mb.active = true;
    m_members.push_back(mb);
    return (int)(m_members.size() - 1);
}

void AudioMixer::removeMember(int memberId)
{
    if (memberId >= 0 && memberId < (int)m_members.size()) {
        m_members[memberId].active = false;
        m_members[memberId].pcm.assign(m_frameSize, 0.0f);
    }
}

void AudioMixer::writePCM(int memberId, const float* pcm, int numSamples)
{
    if (memberId < 0 || memberId >= (int)m_members.size()) return;

    auto& mb = m_members[memberId];
    mb.active = true;
    int copySize = std::min(numSamples, (int)mb.pcm.size());
    memcpy(mb.pcm.data(), pcm, copySize * sizeof(float));
}

void AudioMixer::mix(float* output, int numSamples)
{
    memset(output, 0, numSamples * sizeof(float));
    float maxVal = 0.0f;

    for (int i = 0; i < numSamples; i++) {
        float sum = 0.0f;
        for (size_t m = 0; m < m_members.size(); m++) {
            if (m_members[m].active) {
                sum += m_members[m].pcm[i];
            }
        }
        // 限幅防削波
        if (sum > 1.0f)  sum = 1.0f;
        if (sum < -1.0f) sum = -1.0f;
        output[i] = sum;

        float absVal = std::fabs(sum);
        if (absVal > maxVal) maxVal = absVal;
    }

    m_maxVolume.store(maxVal);
}

void AudioMixer::clear()
{
    m_members.clear();
    m_maxVolume.store(0.0f);
}
```

- [ ] **Step 3: 编译验证（见 Task 14）**

---

### Task 12: 客户端 — AudioEngine (PortAudio 核心)

**文件:**
- 创建: `client/videoMetting/videoMetting/audio/AudioEngine.h`
- 创建: `client/videoMetting/videoMetting/audio/AudioEngine.cpp`

- [ ] **Step 1: 创建 AudioEngine.h**

```cpp
#ifndef AUDIOENGINE_H
#define AUDIOENGINE_H

#include <QObject>
#include <QTimer>
#include <atomic>
#include <map>
#include <portaudio.h>
#include "AudioProcessor.h"
#include "AudioCodec.h"
#include "AudioMixer.h"
#include "JitterBuffer.h"
#include "packdef.h"

class INetMediator;

// 远端成员音频状态
struct RemoteAudioMember {
    uint32_t ssrc;
    int      mixerId;         // AudioMixer 中的索引
    OpusDecoder* decoder;     // 每个远端成员一个解码器
    JitterBuffer jitter;      // 每个远端成员一个 JitterBuffer
};

class AudioEngine : public QObject
{
    Q_OBJECT

public:
    explicit AudioEngine(QObject* parent = nullptr);
    ~AudioEngine();

    // 初始化: 输入输出设备
    bool init(int inDevice = -1, int outDevice = -1);
    void shutdown();

    // 设置远端 SFU 地址 (服务器 IP + UDP 端口)
    void setRemoteAddr(const char* ip, uint16_t port);

    // 设置本地 SSRC
    void setSSRC(uint32_t ssrc) { m_ssrc = ssrc; }
    uint32_t ssrc() const { return m_ssrc; }

    // 本地 UDP 端口 (启动后获取)
    uint16_t localUdpPort() const;

    // 成员管理
    void addRemoteMember(uint32_t ssrc);
    void removeRemoteMember(uint32_t ssrc);
    void clearRemoteMembers();

    // 注入收到的 UDP 数据 (从 UdpMediator 信号来)
    void onUdpReceived(const char* data, int len);

    // 控制
    void setMuted(bool muted);
    bool isMuted() const { return m_muted.load(); }
    float currentVolume() const { return m_currentVolume.load(); }

    // 码率自适应回调 (从 RTCP 反馈)
    void onRTCPFeedback(float lossRate, float jitterMs);

    // INetMediator 引用 (用于发送)
    void setUdpMediator(INetMediator* mediator) { m_udpMediator = mediator; }

signals:
    void SIG_audioError(QString msg);

private:
    // PortAudio 回调
    static int paCallback(const void* input, void* output,
                          unsigned long frameCount,
                          const PaStreamCallbackTimeInfo* timeInfo,
                          PaStreamCallbackFlags statusFlags,
                          void* userData);

    int processAudio(const float* input, float* output, unsigned long frameCount);

private:
    PaStream* m_stream;
    AudioProcessor m_processor;
    AudioCodec m_codec;
    AudioMixer m_mixer;

    // 远端成员 map: SSRC → RemoteAudioMember
    std::map<uint32_t, RemoteAudioMember> m_remoteMembers;

    // 网络
    INetMediator* m_udpMediator;
    uint32_t m_sfuIP;     // 网络字节序
    uint16_t m_sfuPort;

    // 状态 (原子变量，跨线程)
    std::atomic<bool> m_muted;
    std::atomic<float> m_currentVolume;
    std::atomic<bool> m_running;

    // 音频参数
    uint32_t m_ssrc;
    int m_sampleRate;
    int m_channels;
    int m_frameSize;  // 每帧样本数
};

#endif // AUDIOENGINE_H
```

- [ ] **Step 2: 创建 AudioEngine.cpp**

```cpp
#include "AudioEngine.h"
#include "INetMediator.h"
#include <cstring>
#include <cmath>
#include <portaudio.h>

AudioEngine::AudioEngine(QObject* parent)
    : QObject(parent)
    , m_stream(nullptr)
    , m_mixer(480)
    , m_udpMediator(nullptr)
    , m_sfuIP(0)
    , m_sfuPort(0)
    , m_muted(false)
    , m_currentVolume(0.0f)
    , m_running(false)
    , m_ssrc(0)
    , m_sampleRate(48000)
    , m_channels(1)
    , m_frameSize(480)  // 10ms at 48kHz
{
}

AudioEngine::~AudioEngine()
{
    shutdown();
}

bool AudioEngine::init(int inDevice, int outDevice)
{
    PaError err = Pa_Initialize();
    if (err != paNoError) {
        Q_EMIT SIG_audioError(QString("PortAudio init failed: %1").arg(Pa_GetErrorText(err)));
        return false;
    }

    if (!m_processor.init(m_sampleRate, m_channels)) {
        Q_EMIT SIG_audioError("WebRTC AudioProcessing init failed");
        return false;
    }

    if (!m_codec.initEncoder(m_sampleRate, m_channels)) {
        Q_EMIT SIG_audioError("Opus encoder init failed");
        return false;
    }
    if (!m_codec.initDecoder(m_sampleRate, m_channels)) {
        Q_EMIT SIG_audioError("Opus decoder init failed");
        return false;
    }

    // 生成随机 SSRC
    m_ssrc = (uint32_t)(rand() ^ (rand() << 15));

    // 打开 PortAudio 流
    PaStreamParameters inParam;
    inParam.device = inDevice < 0 ? Pa_GetDefaultInputDevice() : inDevice;
    inParam.channelCount = m_channels;
    inParam.sampleFormat = paFloat32;
    inParam.suggestedLatency = Pa_GetDeviceInfo(inParam.device)->defaultLowInputLatency;
    inParam.hostApiSpecificStreamInfo = nullptr;

    PaStreamParameters outParam;
    outParam.device = outDevice < 0 ? Pa_GetDefaultOutputDevice() : outDevice;
    outParam.channelCount = m_channels;
    outParam.sampleFormat = paFloat32;
    outParam.suggestedLatency = Pa_GetDeviceInfo(outParam.device)->defaultLowOutputLatency;
    outParam.hostApiSpecificStreamInfo = nullptr;

    err = Pa_OpenStream(&m_stream,
        &inParam, &outParam,
        m_sampleRate, m_frameSize,
        paNoFlag,
        paCallback, this);

    if (err != paNoError) {
        Q_EMIT SIG_audioError(QString("PortAudio open stream failed: %1").arg(Pa_GetErrorText(err)));
        return false;
    }

    m_running.store(true);
    err = Pa_StartStream(m_stream);
    if (err != paNoError) {
        Q_EMIT SIG_audioError(QString("PortAudio start stream failed: %1").arg(Pa_GetErrorText(err)));
        return false;
    }

    return true;
}

void AudioEngine::shutdown()
{
    m_running.store(false);

    if (m_stream) {
        Pa_StopStream(m_stream);
        Pa_CloseStream(m_stream);
        m_stream = nullptr;
    }
    Pa_Terminate();
}

uint16_t AudioEngine::localUdpPort() const
{
    // 返回 UdpMediator 绑定的端口
    // 由外部调用 UdpMediator 的 getPort() 方法
    return 0;
}

void AudioEngine::setRemoteAddr(const char* ip, uint16_t port)
{
    m_sfuIP = inet_addr(ip);
    m_sfuPort = port;
}

void AudioEngine::addRemoteMember(uint32_t ssrc)
{
    if (m_remoteMembers.find(ssrc) != m_remoteMembers.end()) return;

    RemoteAudioMember member;
    member.ssrc = ssrc;

    int err = 0;
    member.decoder = opus_decoder_create(m_sampleRate, m_channels, &err);
    if (err != OPUS_OK) return;

    member.mixerId = m_mixer.addMember(ssrc);
    m_remoteMembers[ssrc] = member;
}

void AudioEngine::removeRemoteMember(uint32_t ssrc)
{
    auto it = m_remoteMembers.find(ssrc);
    if (it == m_remoteMembers.end()) return;

    m_mixer.removeMember(it->second.mixerId);
    opus_decoder_destroy(it->second.decoder);
    m_remoteMembers.erase(it);
}

void AudioEngine::clearRemoteMembers()
{
    for (auto& pair : m_remoteMembers) {
        opus_decoder_destroy(pair.second.decoder);
    }
    m_remoteMembers.clear();
    m_mixer.clear();
}

void AudioEngine::setMuted(bool muted)
{
    m_muted.store(muted);
}

void AudioEngine::onUdpReceived(const char* data, int len)
{
    if (!m_running.load()) return;

    // 简化处理: 假设数据是 Opus 帧 (不含 RTP 头，由 oRTP 剥离)
    // 实际使用 oRTP 时: rtp_session_recv_with_ts() 自动解析 RTP 头
    // 这里简化: 手动解析 RTP 头

    if (len < 12) return;  // 最小 RTP 头

    // 解析 RTP 头
    uint32_t ssrc = 0;
    uint16_t seq = 0;
    memcpy(&ssrc, data + 8, 4);
    ssrc = ntohl(ssrc);
    memcpy(&seq, data + 2, 2);
    seq = ntohs(seq);

    auto it = m_remoteMembers.find(ssrc);
    if (it == m_remoteMembers.end()) return;

    // RTP payload (Opus 数据)
    const uint8_t* opusData = (const uint8_t*)(data + 12);
    int opusLen = len - 12;

    // 喂入 JitterBuffer
    it->second.jitter.push(seq, opusData, opusLen);
}

void AudioEngine::onRTCPFeedback(float lossRate, float jitterMs)
{
    m_codec.updateBitrate(lossRate);
}

int AudioEngine::paCallback(const void* input, void* output,
                            unsigned long frameCount,
                            const PaStreamCallbackTimeInfo* timeInfo,
                            PaStreamCallbackFlags statusFlags,
                            void* userData)
{
    AudioEngine* self = (AudioEngine*)userData;
    return self->processAudio((const float*)input, (float*)output, frameCount);
}

int AudioEngine::processAudio(const float* input, float* output, unsigned long frameCount)
{
    int frames = (int)frameCount;

    // ==== 发送链路 ====

    // 暂存远端混音 (用于 AEC 参考)
    float mixedForSpeaker[480];
    memset(mixedForSpeaker, 0, sizeof(mixedForSpeaker));

    // 从混音 buffer 中读取远端混合音频 → 用于播放 + AEC 参考
    m_mixer.mix(mixedForSpeaker, frames);

    // 写回播放
    memcpy(output, mixedForSpeaker, frames * sizeof(float));

    // ==== 接收链路 (JitterBuffer → 解码 → 混音) ====

    for (auto& pair : m_remoteMembers) {
        uint8_t opusBuf[1024];
        int opusLen = 0;
        if (pair.second.jitter.pop(opusBuf, opusLen)) {
            // 有帧，正常解码
            float pcmOut[480];
            int decoded = opus_decode_float(pair.second.decoder,
                opusBuf, opusLen, pcmOut, frames, 0);
            if (decoded > 0) {
                m_mixer.writePCM(pair.second.mixerId, pcmOut, decoded);
            }
        } else {
            // 丢帧，PLC
            float pcmOut[480];
            int decoded = opus_decode_float(pair.second.decoder,
                nullptr, 0, pcmOut, frames, 1);
            if (decoded > 0) {
                m_mixer.writePCM(pair.second.mixerId, pcmOut, decoded);
            }
        }
    }

    // ==== 近端处理 (AEC + ANS + AGC) ====

    if (input && !m_muted.load()) {
        float micBuf[480];
        memcpy(micBuf, input, frames * sizeof(float));

        // 喂远端参考 (扬声器将要播放的声音)
        m_processor.processReverseStream(mixedForSpeaker, frames);

        // 处理近端 (麦克风)
        m_processor.processStream(micBuf, frames);

        // 编码
        uint8_t encoded[1024];
        int encLen = m_codec.encode(micBuf, frames, encoded, sizeof(encoded));

        if (encLen > 0 && m_udpMediator && m_sfuPort > 0) {
            // 手动添加 RTP 头 + 发送 (简化版，后续对接 oRTP)
            uint8_t rtpPacket[1500];
            // RTP 固定头 12 字节
            rtpPacket[0] = 0x80;  // V=2, P=0, X=0, CC=0
            rtpPacket[1] = 0x60;  // M=0, PT=96 (dynamic for Opus)
            uint16_t netSeq = htons(m_rtpSeq++);
            memcpy(rtpPacket + 2, &netSeq, 2);
            uint32_t netTs = htonl(m_rtpTs);
            memcpy(rtpPacket + 4, &netTs, 4);
            m_rtpTs += frames;
            uint32_t netSSRC = htonl(m_ssrc);
            memcpy(rtpPacket + 8, &netSSRC, 4);
            memcpy(rtpPacket + 12, encoded, encLen);

            m_udpMediator->SendData(m_sfuIP, (char*)rtpPacket, 12 + encLen);
        }

        // 更新本地音量
        float maxVal = 0.0f;
        for (int i = 0; i < frames; i++) {
            float absVal = std::fabs(micBuf[i]);
            if (absVal > maxVal) maxVal = absVal;
        }
        m_currentVolume.store(maxVal);
    } else {
        m_currentVolume.store(0.0f);
    }

    return paContinue;
}
```

需要在 AudioEngine.h 中补充 RTP 序号字段:

```cpp
    // RTP 序号管理
    uint16_t m_rtpSeq = 0;
    uint32_t m_rtpTs = 0;
```

- [ ] **Step 3: 编译验证（见 Task 14）**

---

### Task 13: 客户端 — UdpMediator 扩展

**文件:**
- 修改: `client/videoMetting/videoMetting/netapi/mediator/UdpMediator.h`
- 修改: `client/videoMetting/videoMetting/netapi/mediator/UdpMediator.cpp`

- [ ] **Step 1: UdpMediator.h — 新增获取端口方法**

在 `CloseNet()` 声明之后追加:

```cpp
    // 获取绑定的本地端口
    uint16_t getLocalPort();
```

- [ ] **Step 2: UdpMediator.cpp — 实现 getLocalPort()**

```cpp
uint16_t UdpMediator::getLocalPort()
{
    // 通过 UdpNet 拿到 sock，调用 getsockname 获取端口
    // 简化: 直接返回存下来的端口
    return m_port;
}
```

- [ ] **Step 3: 编译验证**

---

### Task 14: 客户端 — MeetingDialog UI 改造

**文件:**
- 修改: `client/videoMetting/videoMetting/meetingdialog.h`
- 修改: `client/videoMetting/videoMetting/meetingdialog.cpp`

- [ ] **Step 1: meetingdialog.h — 新增音频控制成员和槽函数**

新增 include:

```cpp
#include <QProgressBar>
#include <QSlider>
#include <QTimer>
#include <atomic>
```

新增信号:

```cpp
    void SIG_muteChanged(bool muted);
```

新增 public slots:

```cpp
    void on_pb_mute_clicked();
    void on_volumeSlider_changed(int value);
    void on_audioTimer_timeout();
    void addParticipant(int userid, QString userName, uint32_t ssrc);
    void removeParticipant(uint32_t ssrc);
    void setParticipantSpeaking(uint32_t ssrc, bool speaking);
```

新增成员变量:

```cpp
    QProgressBar* m_volumeBar;
    QSlider*      m_volumeSlider;
    QTimer*       m_audioTimer;
    bool          m_isMuted;
    std::atomic<float>* m_pCurrentVolume;  // 指向 AudioEngine 的原子变量
```

- [ ] **Step 2: meetingdialog.cpp — 初始化音频控件**

在 `initUI()` 中（或构造函数中）追加:

```cpp
    // 音频控制初始化
    m_isMuted = false;
    m_pCurrentVolume = nullptr;

    // 连接静音按钮
    connect(ui->pb_mute, SIGNAL(clicked()), this, SLOT(on_pb_mute_clicked()));

    // 音量指示器 (放在 bottomBar 或 leftPanel)
    m_volumeBar = new QProgressBar(this);
    m_volumeBar->setRange(0, 100);
    m_volumeBar->setValue(0);
    m_volumeBar->setTextVisible(false);
    m_volumeBar->setFixedHeight(6);
    m_volumeBar->setStyleSheet(
        "QProgressBar { background: #E8E8E8; border: none; border-radius: 3px; }"
        "QProgressBar::chunk { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,"
        "stop:0 #52C41A, stop:0.6 #FAAD14, stop:1 #FF4D4F); border-radius: 3px; }"
    );
    // 插入到 leftPanel 布局中
    // 可添加到 ui->leftLayout 中

    // 音量滑块
    m_volumeSlider = new QSlider(Qt::Horizontal, this);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(80);
    m_volumeSlider->setFixedWidth(150);
    connect(m_volumeSlider, SIGNAL(valueChanged(int)), this, SLOT(on_volumeSlider_changed(int)));

    // 定时器刷新 UI (50ms)
    m_audioTimer = new QTimer(this);
    connect(m_audioTimer, SIGNAL(timeout()), this, SLOT(on_audioTimer_timeout()));
```

- [ ] **Step 3: meetingdialog.cpp — 实现槽函数**

```cpp
void MeetingDialog::on_pb_mute_clicked()
{
    m_isMuted = !m_isMuted;
    if (m_isMuted) {
        ui->pb_mute->setText("取消静音");
        ui->pb_mute->setStyleSheet(
            "QPushButton { padding: 10px 28px; font-size: 15px; border-radius: 6px; "
            "background-color: #FF4D4F; color: white; border: none; }"
            "QPushButton:hover { background-color: #FF7875; }");
    } else {
        ui->pb_mute->setText("静音");
        ui->pb_mute->setStyleSheet(
            "QPushButton { padding: 10px 28px; font-size: 15px; border-radius: 6px; "
            "border: 1px solid #D9D9D9; background: white; }"
            "QPushButton:hover { border-color: #1890FF; color: #1890FF; }");
    }
    Q_EMIT SIG_muteChanged(m_isMuted);
}

void MeetingDialog::on_volumeSlider_changed(int value)
{
    // 扬声器音量控制 (传给 AudioEngine / PortAudio)
    Q_UNUSED(value);
}

void MeetingDialog::on_audioTimer_timeout()
{
    // 刷新音量指示器
    if (m_pCurrentVolume) {
        float vol = m_pCurrentVolume->load();
        int pct = (int)(vol * 100.0f);
        if (pct > 100) pct = 100;
        m_volumeBar->setValue(pct);
    }
}

void MeetingDialog::addParticipant(int userid, QString userName, uint32_t ssrc)
{
    Q_UNUSED(ssrc);
    QString text = QString("%1").arg(userName);
    ui->participantList->addItem(text);
    ui->lb_participantTitle->setText(
        QString("参与者 (%1)").arg(ui->participantList->count()));
}

void MeetingDialog::removeParticipant(uint32_t ssrc)
{
    Q_UNUSED(ssrc);
    // 简化: 由成员同步协议清空后重建列表
}

void MeetingDialog::setParticipantSpeaking(uint32_t ssrc, bool speaking)
{
    Q_UNUSED(ssrc);
    Q_UNUSED(speaking);
    // 说话状态指示 (后续优化)
}
```

- [ ] **Step 4: 编译验证（见 Task 16）**

---

### Task 15: 客户端 — CKernel 音频集成

**文件:**
- 修改: `client/videoMetting/videoMetting/ckernel.h`
- 修改: `client/videoMetting/videoMetting/ckernel.cpp`

- [ ] **Step 1: ckernel.h — 新增 include 和成员**

```cpp
#include "audio/AudioEngine.h"
```

新增槽函数声明:

```cpp
    // 音频协议响应
    void slot_dealAudioRegisterRs(uint socket, char* buf, int nlen);
    void slot_dealAudioUnregisterRs(uint socket, char* buf, int nlen);
    void slot_dealRoomMembersSync(uint socket, char* buf, int nlen);

    // 音频控制
    void slot_startAudio(int roomId);
    void slot_stopAudio();
    void slot_onMuteChanged(bool muted);
```

新增成员变量:

```cpp
    AudioEngine*    m_audioEngine;
    INetMediator*   m_udpClient;   // UDP 客户端 (已有 UdpMediator)
    int             m_currentRoomId;
```

- [ ] **Step 2: ckernel.cpp — setNetMap() 补充音频协议映射**

在 setNetMap() 中追加:

```cpp
    NetMap(_DEF_PACK_AUDIO_REGISTER_RS)   = &CKernel::slot_dealAudioRegisterRs;
    NetMap(_DEF_PACK_AUDIO_UNREGISTER_RS) = &CKernel::slot_dealAudioUnregisterRs;
    NetMap(_DEF_PACK_ROOM_MEMBERS_SYNC)   = &CKernel::slot_dealRoomMembersSync;
```

- [ ] **Step 3: ckernel.cpp — 构造函数中初始化音频**

在构造函数中追加:

```cpp
    m_audioEngine = nullptr;
    m_udpClient  = new UdpMediator;
    m_currentRoomId = 0;

    connect(m_udpClient, SIGNAL(SIG_ReadyData(uint,char*,int)),
            this, SLOT(slot_dealAudioData(uint,char*,int)));

    m_udpClient->OpenNet("0.0.0.0", 0);  // 绑定随机端口
```

需要新增 `slot_dealAudioData` 槽来处理 UDP 收到的音频数据:

```cpp
void CKernel::slot_dealAudioData(uint socket, char* buf, int nlen)
{
    if (m_audioEngine) {
        m_audioEngine->onUdpReceived(buf, nlen);
    }
    delete[] buf;  // 注意: UDP 的 DealData new 出来的 buf 需要回收
}
```

在 ckernel.h 中补充声明:

```cpp
    void slot_dealAudioData(uint socket, char* buf, int nlen);
```

- [ ] **Step 4: ckernel.cpp — 修改 slot_dealCreateRoomRs 和 slot_dealJoinRoomRs**

在进入房间成功后调用 `slot_startAudio`:

```cpp
// slot_dealCreateRoomRs 末尾追加:
    slot_startAudio(rs->roomId);

// slot_dealJoinRoomRs 末尾追加:
    slot_startAudio(rs->roomId);
```

- [ ] **Step 5: ckernel.cpp — 实现 slot_startAudio / slot_stopAudio**

```cpp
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
        connect(m_meetingDialog, SIGNAL(SIG_muteChanged(bool)),
                this, SLOT(slot_onMuteChanged(bool)));

        // 让 MeetingDialog 访问音量原子变量
        // m_meetingDialog->setVolumeAtomic(m_audioEngine->currentVolume());
    }

    // TCP 发送音频注册请求
    STRU_AUDIO_REGISTER_RQ rq;
    rq.userid = m_userid;
    rq.roomId = roomId;
    rq.ssrc = m_audioEngine->ssrc();
    rq.udp_port = 0;  // 服务端通过 recvfrom 获取

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}

void CKernel::slot_stopAudio()
{
    // TCP 发送音频注销请求
    if (m_currentRoomId > 0 && m_userid > 0) {
        STRU_AUDIO_UNREGISTER_RQ rq;
        rq.userid = m_userid;
        rq.roomId = m_currentRoomId;
        m_client->SendData(0, (char*)&rq, sizeof(rq));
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
```

- [ ] **Step 6: ckernel.cpp — 实现音频协议响应槽函数**

```cpp
void CKernel::slot_dealAudioRegisterRs(uint socket, char* buf, int nlen)
{
    STRU_AUDIO_REGISTER_RS* rs = (STRU_AUDIO_REGISTER_RS*)buf;
    if (rs->result == audio_register_success) {
        qDebug() << "Audio registered successfully, SFU port:" << rs->sfu_port;
    } else {
        QMessageBox::warning(m_meetingDialog, "音频错误", "音频注册失败 (SSRC可能冲突)");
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
        // 同步远端成员
        m_audioEngine->clearRemoteMembers();

        // 更新 MeetingDialog 参与者列表
        if (m_meetingDialog) {
            // 清空重建
            // m_meetingDialog->clearParticipants();
            for (int i = 0; i < sync->count; i++) {
                if (sync->members[i].userid != m_userid) {
                    m_audioEngine->addRemoteMember(sync->members[i].ssrc);
                }
                // m_meetingDialog->addParticipant(...)
            }
        }
    }
}
```

- [ ] **Step 7: 修改 slot_leaveRoom 调用 slot_stopAudio**

在 `slot_leaveRoom` 开头加入:

```cpp
    slot_stopAudio();
```

- [ ] **Step 8: 编译验证（见 Task 16）**

---

### Task 16: 客户端 — .pro 文件更新

**文件:**
- 修改: `client/videoMetting/videoMetting/videoMetting.pro`

- [ ] **Step 1: 新增音频源文件和头文件**

在 SOURCES 中追加:

```qmake
SOURCES += \
    ...
    audio/AudioEngine.cpp \
    audio/AudioProcessor.cpp \
    audio/AudioCodec.cpp \
    audio/JitterBuffer.cpp \
    audio/AudioMixer.cpp
```

在 HEADERS 中追加:

```qmake
HEADERS += \
    ...
    audio/AudioEngine.h \
    audio/AudioProcessor.h \
    audio/AudioCodec.h \
    audio/JitterBuffer.h \
    audio/AudioMixer.h
```

- [ ] **Step 2: 新增 include 路径和库链接**

```qmake
# vcpkg include paths
VCPKG_ROOT = C:/vcpkg/installed/x64-windows
INCLUDEPATH += $$VCPKG_ROOT/include
INCLUDEPATH += $$VCPKG_ROOT/include/opus
INCLUDEPATH += $$VCPKG_ROOT/include/ortp
INCLUDEPATH += ./audio/

# vcpkg library paths
LIBS += -L$$VCPKG_ROOT/lib
LIBS += -lportaudio_x64 -lopus -lwebrtc_audio_processing -lortp
```

- [ ] **Step 3: 在 Qt Creator 中完整编译**

执行: Qt Creator → Build → Rebuild All

修复编译错误（可能存在 API 差异需要调整）。

预期: 编译通过，无错误。

---

### Task 17: 服务端编译 + 联调验证

- [ ] **Step 1: 编译服务端**

```bash
cd server/src && make clean && make
```
预期: 编译通过。

- [ ] **Step 2: 启动服务端**

```bash
./server 8000
```
预期输出包含:
```
UDP socket ready on port 8001, fd=X
server running
```

- [ ] **Step 3: 启动两个客户端，测试完整流程**

```
客户端 A:
1. 登录 → 进入 MainDialog
2. 创建房间 → 进入 MeetingDialog
3. 检查: 音频引擎是否正常启动 (qDebug 确认)
4. 测试静音按钮

客户端 B:
1. 登录 → 进入 MainDialog
2. 加入房间 → 进入 MeetingDialog
3. A 说话 → B 应该能听到

验证要点:
- 双向语音正常
- 静音/取消静音正常
- 离开会议 → 音频注销正常
- 服务端日志: Audio registered / SFU forward / Audio unregistered
```

---

## 注意事项

1. **vcpkg 路径**: 根据实际 vcpkg 安装位置调整 `VCPKG_ROOT`。
2. **WebRTC APM API 版本差异**: freedesktop.org 独立提取版和 Google 官方版 API 有差异，需要根据实际安装的版本调整 `AudioProcessor.cpp` 中的 API 调用。
3. **oRTP 集成**: 当前 AudioEngine 使用手动 RTP 头构造，后续阶段可用 oRTP 的 `rtp_session_send_with_ts` 替代，代码量更少且支持 RTCP 自动收发。
4. **线程安全**: PortAudio 回调在音频线程，所有共享状态必须用 `std::atomic`。MeetingDialog 的 `m_audioTimer` 在 Qt 主线程，通过读原子变量刷 UI。
5. **序列化**: 服务端 `sfuForwardPacket` 中读取 SSRC 使用了 `memcpy` + `ntohl`，假设 RTP 头为标准格式（12 字节固定头），生产环境应使用 oRTP 或更严谨的解析。
6. **服务端 UDP 线程**: 新创建的 SFU UDP 接收线程需要注意线程安全（`m_roomMap` 和 `m_ssrcMap` 的并发访问），建议使用互斥锁或确保 UDP 线程只在 epoll 线程出错后单线程访问。
