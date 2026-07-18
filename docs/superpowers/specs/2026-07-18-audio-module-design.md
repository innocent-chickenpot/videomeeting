# 音频模块 — 设计规格文档

> 日期: 2026-07-18 | 状态: ✅ 已确认

## 1. 概述

基于现有 C/S 架构视频会议项目，实现完整的实时音频模块。采用 SFU（Selective Forwarding Unit）架构，服务端只做包转发不编解码，客户端负责音频采集、3A 处理、编解码和混音播放。

## 2. 核心决策

| 维度 | 决策 | 原因 |
|------|------|------|
| 采集/播放 | PortAudio | 采集播放同一回调，天然对齐 AEC，延迟低 |
| 3A 处理 | WebRTC AudioProcessing (独立库) | AEC + ANS + AGC 效果业界标准，vcpkg 独立安装 |
| 音频编解码 | libopus | IETF 标准，内置 FEC + PLC，独立轻量 C 库 |
| RTP/RTCP | oRTP | 成熟的 VOIP 库，RTP 打包/解析 + RTCP 报告全套 |
| JitterBuffer | 自写增强版 | ~200 行，自适应缓冲 + Opus PLC，80% NetEQ 效果 |
| 码率自适应 | 自写 | 读 RTCP 丢包率 → 调 Opus 码率 + 开关 FEC，~50 行 |
| 传输架构 | SFU (集成到现有 server) | 服务端只转发不编解码，CPU 低；集成共用 m_roomMap |
| SFU 部署 | 集成到现有 server 进程 | TCP:8000 信令 + UDP:8001 媒体，epoll 同时监听 |
| 线程协调 | std::atomic + Qt 跨线程信号 | 高频用原子变量，低频用 Qt 信号 |
| 混音 | 客户端混音 | SFU 不碰编解码；客户端收到多路流后本地解码叠加 |

## 3. 技术栈清单

| # | 组件 | 来源 | 安装方式 |
|---|------|------|---------|
| 1 | PortAudio | portaudio.com / GitHub | vcpkg install portaudio |
| 2 | WebRTC AudioProcessing | freedesktop.org 独立提取版 | vcpkg install webrtc-audio-processing |
| 3 | libopus | opus-codec.org / GitHub | vcpkg install opus |
| 4 | oRTP | gitlab.com/belledonnecommunications/ortp | vcpkg install ortpp |
| 5 | Qt5.11 | 已有 | 已安装 |

## 4. 整体架构

```
┌─────────────────────────────────────────────────────────────────────┐
│  客户端 (Windows / Qt5.11)                                           │
│                                                                     │
│  ┌─────────────────────────────────────┐                            │
│  │        Qt 主线程（UI）               │                            │
│  │  MeetingDialog                       │                            │
│  │  ├── 成员列表                         │                            │
│  │  ├── 音量指示器                       │                            │
│  │  ├── 静音按钮 → std::atomic          │                            │
│  │  └── QTimer → 读 std::atomic 刷 UI   │                            │
│  └─────────────────────────────────────┘                            │
│                    │                                                │
│  ┌─────────────────┼──────────────────┐                             │
│  │  CKernel (单例，协议映射)            │                             │
│  │  ├── TCP 信令 (已有)                │                             │
│  │  └── SFU 房间信息同步 (新增)         │                             │
│  └────────────────────────────────────┘                             │
│                    │                                                │
│  ┌─────────────────┴──────────────────┐                             │
│  │        PortAudio 音频线程            │                             │
│  │  每 10ms 回调：                      │                             │
│  │  ┌─→ 采集 PCM ──→ 3A ──→ Opus编码   │                             │
│  │  │    → oRTP打包 → Udp发送           │                             │
│  │  └─→ Udp接收 → JitterBuffer         │                             │
│  │       → Opus解码 → 混音 → 播放       │                             │
│  └─────────────────────────────────────┘                             │
└─────────────────────────────────────────────────────────────────────┘
                                  │  UDP (媒体 RTP/RTCP)
                                  │  TCP (信令)
                                  ▼
┌─────────────────────────────────────────────────────────────────────┐
│  服务端 (单进程，epoll 监听 TCP + UDP)                                 │
│                                                                     │
│  TCP :8000                          UDP :8001                       │
│  ├── 登录/注册 (已有)                ├── SFU 包转发                    │
│  ├── 创建/加入/离开房间 (已有)        │   1. 收 RTP 包                  │
│  ├── 管理 m_roomMap                 │   2. 读 SSRC 知谁发            │
│  └── 成员添加/离开时通知 SFU          │   3. 查 m_roomMap → 找同房间人   │
│                                      │   4. 原样复制 → 发给其他人       │
│                                      └── 不碰 Opus，不编解码           │
│                           │                                         │
│                    └── 共享 m_roomMap ──┘                            │
└─────────────────────────────────────────────────────────────────────┘
```

## 5. 客户端音频流水线

### 5.1 发送链路 (上行)

```
PortAudio 回调 (每 10ms 触发一次, 48kHz, 1ch, 16bit, 480 samples/frame)

  PortAudio 回调
    ├── input = 麦克风 PCM (960 bytes = 480 samples × 16bit)
    └── output = 远端混音 PCM (待播放)
    ▼
  WebRTC AudioProcessing::ProcessReverseStream(output)    ← 喂远端参考
  WebRTC AudioProcessing::ProcessStream(input)             ← 3A处理
    │ input 现在被清理过了 (去回声 + 降噪 + 增益)
    ▼
  if (m_muted.load()) → 发送静音标记 (不发音频帧)
    │ 或发极低码率的 DTX 舒适噪声帧
    ▼
  opus_encode(pcm, 480, opus_pkt, 4000)   ← 编码为 Opus 帧
    │ 码率由 m_bitrate.load() 动态控制
    │ FEC 由 m_fec.load() 动态开关
    ▼
  oRTP: rtp_session_send_with_ts(session, opus_pkt, len, ts)
    │ 自动加 RTP 头 (SSRC + seq + timestamp)
    ▼
  m_udpMediator->SendData(serverIP, udp_port, rtp_full_pkt, len)
    │ 发往 SFU 服务器 UDP:8001
    ▼
  oRTP: RTCP 自动发送 (每 5 秒)
    含发送者报告 (SR): NTP时间戳、已发包数、已发字节数
```

### 5.2 接收链路 (下行)

```
m_udpMediator 收到 UDP 包
  │ 判断: RTP 包 or RTCP 包？
  │
  ├── RTP 包:
  │   oRTP: rtp_session_recv_with_ts() → 解析 SSRC, seq, ts
  │   按 SSRC 分拣 → 送入对应 JitterBuffer
  │   JitterBuffer: 缓冲 + 排序 + 检测丢包
  │   每 20ms 节奏取出:
  │     帧在 → opus_decode() → PCM
  │     帧丢 → opus_decode(NULL, ... fec=1) → PLC 补一帧
  │   多人的 PCM 叠加混音 → 写入混音 buffer
  │   下次 PortAudio 回调时读取混音 buffer → 写入 output → 播放
  │   更新丢包统计 → m_remote_loss_rate (原子变量)
  │
  └── RTCP 包:
      oRTP 自动解析 → 提取丢包率、延迟、jitter
      → 更新 m_remote_loss_rate (原子变量)
      → 音频线程下次回调时读 → 调 Opus 码率 + FEC
```

## 6. SFU 服务端设计

### 6.1 初始化

```
epoll_create()
  ├── epoll_ctl(ADD, tcp_fd, :8000)    ← 已有
  └── epoll_ctl(ADD, udp_fd, :8001)    ← 新增，一行

共享数据结构 (CLogic 中):
  m_roomMap: map<int, RoomInfo>           ← 已有

  struct RoomMember {
      int userid;                          ← 已有（代码中直接存放）
      char userName[_MAX_SIZE];            ← 已有
      sock_fd clientfd;                     ← 已有
      sockaddr_in udp_addr;                ← 新增
      uint32_t ssrc;                        ← 新增
  };

  // 辅助快速查找: ssrc → {roomId, userid}
  std::map<uint32_t, std::pair<int, int>> m_ssrcMap;  ← 新增
```

### 6.2 UDP 包到达处理

```
epoll_wait → udp_fd 可读
  │
  ▼
recvfrom(udp_fd, buf, &client_addr)
  │ client_addr = 发送者的 IP:端口
  ▼
解析 RTP 头
  ├── SSRC: 谁发的
  ├── seq:  第几帧
  └── payload: Opus 数据 (不碰)
  │
  ▼
查找发送者: m_ssrcMap[ssrc] → {roomId, userid}
  │
  ▼
遍历转发 (原样复制):

  auto& roomInfo = m_roomMap[roomId];
  for (auto& member : roomInfo.members) {
      if (member.ssrc == pkt_ssrc) continue;  // 不发给自己
      sendto(udp_fd, buf, len, &member.udp_addr);
  }
```

### 6.3 RTCP 包处理

RTCP 包同样逻辑，不解析内容，原样转发。通过 SSRC 找到房间，转发给同房间其他成员。

### 6.4 成员断线清理

当 TCP 连接断开时 (已有逻辑)：
- 从该成员的 RoomMember 中清除 ssrc + udp_addr
- 从 m_ssrcMap 中移除对应条目
- 推送 STRU_ROOM_MEMBERS_SYNC 给剩余成员

## 7. 通信协议

### 7.1 协议号定义

协议号从 10010 开始（10000-10009 已用于登录注册和房间管理）：

```cpp
// 信令协议 (TCP :8000)
#define _DEF_PACK_AUDIO_REGISTER_RQ   (_DEF_PACK_BASE + 10)  // 10010
#define _DEF_PACK_AUDIO_REGISTER_RS   (_DEF_PACK_BASE + 11)  // 10011
#define _DEF_PACK_AUDIO_UNREGISTER_RQ (_DEF_PACK_BASE + 12)  // 10012
#define _DEF_PACK_AUDIO_UNREGISTER_RS (_DEF_PACK_BASE + 13)  // 10013
#define _DEF_PACK_ROOM_MEMBERS_SYNC   (_DEF_PACK_BASE + 14)  // 10014
```

### 7.2 协议结构体

```cpp
// 音频注册请求 — 进入房间后客户端通过 TCP 发送
typedef struct STRU_AUDIO_REGISTER_RQ {
    STRU_AUDIO_REGISTER_RQ() : type(_DEF_PACK_AUDIO_REGISTER_RQ),
        userid(0), roomId(0), ssrc(0), udp_port(0) {}
    PackType type;         // 10010
    int userid;
    int roomId;
    uint32_t ssrc;         // 客户端随机生成的 SSRC
    uint16_t udp_port;     // 客户端 UDP 监听端口
} STRU_AUDIO_REGISTER_RQ;

// 音频注册响应 — 服务端返回
typedef struct STRU_AUDIO_REGISTER_RS {
    STRU_AUDIO_REGISTER_RS() : type(_DEF_PACK_AUDIO_REGISTER_RS),
        result(0), sfu_port(0) {}
    PackType type;         // 10011
    int result;            // 0=失败 1=成功
    uint16_t sfu_port;     // SFU UDP 端口 (8001)
} STRU_AUDIO_REGISTER_RS;

// 音频注销请求
typedef struct STRU_AUDIO_UNREGISTER_RQ {
    STRU_AUDIO_UNREGISTER_RQ() : type(_DEF_PACK_AUDIO_UNREGISTER_RQ),
        userid(0), roomId(0) {}
    PackType type;         // 10012
    int userid;
    int roomId;
} STRU_AUDIO_UNREGISTER_RQ;

// 音频注销响应
typedef struct STRU_AUDIO_UNREGISTER_RS {
    STRU_AUDIO_UNREGISTER_RS() : type(_DEF_PACK_AUDIO_UNREGISTER_RS),
        result(0) {}
    PackType type;         // 10013
    int result;
} STRU_AUDIO_UNREGISTER_RS;

// 成员列表同步 — 有人加入/离开时推送给同房间所有人
#define _MAX_ROOM_MEMBERS  (50)

typedef struct STRU_ROOM_MEMBERS_SYNC {
    STRU_ROOM_MEMBERS_SYNC() : type(_DEF_PACK_ROOM_MEMBERS_SYNC),
        roomId(0), count(0) {}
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

### 7.3 音频接入流程

```
1. 客户端通过 TCP 加入房间 (已有 JoinRoomRq)
   ↓
2. 客户端初始化音频: PortAudio 指定本地 UDP 端口(随机)
   ↓
3. 客户端通过 TCP 发送 STRU_AUDIO_REGISTER_RQ
     含: userid, roomId, SSRC, udp_port
   ↓
4. 服务端收到 → 通过 recvfrom 自动获取 IP 补全 udp_addr
     更新 RoomMember 的 udp_addr + ssrc
     更新 m_ssrcMap
     返回 STRU_AUDIO_REGISTER_RS (sfu_port: 8001)
   ↓
5. 服务端推送 STRU_ROOM_MEMBERS_SYNC 给同房间所有人
     含全部成员的 userid, userName, SSRC
   ↓
6. 客户端收到 → 知道有哪些人 → 开始收他们的 RTP 流
     同时开始发自己的 RTP 流 → SFU
```

> **说明**: 客户端发送 `udp_port` 给服务端，服务端通过 `recvfrom` 获取 IP 自动补全地址。不需要客户端自己填 IP（NAT 后的公网 IP 客户端不知道）。

### 7.4 离开音频流程

```
客户端 `→ TCP 发送 STRU_AUDIO_UNREGISTER_RQ
服务端 → 从 RoomMember 清除 ssrc + udp_addr
        → 从 m_ssrcMap 移除
        → 推送 STRU_ROOM_MEMBERS_SYNC 给剩余成员
        → 返回 STRU_AUDIO_UNREGISTER_RS
```

### 7.5 协议全景

| 协议号 | 名称 | 方向 | 传输 | 用途 |
|--------|------|------|------|------|
| 10000-10009 | (已有) | TCP | TCP | 登录/注册/房间管理 |
| 10010-10011 | AUDIO_REGISTER | TCP | TCP | 音频加入 SFU |
| 10012-10013 | AUDIO_UNREGISTER | TCP | TCP | 音频离开 SFU |
| 10014 | ROOM_MEMBERS_SYNC | 服务端→客户端 | TCP | 成员变化通知 |
| RTP | 音频帧 | 客户端↔SFU | UDP | Opus 音频数据，每 10ms |
| RTCP SR/RR | 统计报告 | 客户端↔SFU | UDP | 丢包率/延迟反馈，每 5s |

## 8. JitterBuffer + 码率自适应

### 8.1 JitterBuffer 设计

每个远端成员一个 JitterBuffer 实例：

```
class JitterBuffer {
    // 配置
    static const int MIN_DELAY_MS = 60;    // 最少缓存 3 帧
    static const int MAX_DELAY_MS = 200;   // 最多缓存 10 帧
    static const int FRAME_MS    = 20;     // 每帧 20ms

    std::deque<Frame> m_buffer;            // 有序帧队列
    int m_current_delay_ms = 60;           // 当前缓冲深度
    unsigned int m_last_seq = 0;           // 上次取出的序号
    float m_loss_rate = 0.0f;              // 丢包率

public:
    // 收包 → 按 seq 插入有序队列
    void push(uint16_t seq, uint32_t ts, uint8_t* data, int len);

    // 每 20ms 定时取一帧 → 解码播放
    int pop(int16_t* pcm_out, int frame_size);

    // 获取丢包率 (供 RTCP RR 使用)
    float lossRate();
};
```

pop() 逻辑：
1. 缓冲不够 MIN_DELAY_MS → Opus PLC 补一帧
2. 下一帧在队列中 → opus_decode() 正常解码
3. 下一帧丢了 → opus_decode(NULL, NULL, 0, pcm, 960, 1) → PLC 补
4. 缓冲太满(>MAX_DELAY_MS) → 跳帧加速
5. 连续丢 5+ 包 → 自动加大缓冲到 MAX_DELAY_MS

### 8.2 码率自适应

| 丢包率 | 码率 | FEC | 效果 |
|--------|------|-----|------|
| < 3% | 32 kbps | 关 | 高质量语音 |
| 3% - 8% | 20 kbps | 开 | 抗丢包 |
| 8% - 15% | 12 kbps | 开 | 低码率保障 |
| > 15% | 6 kbps | 开 | 极限保底 |

```
// 音频线程每收到一个 RTCP 反馈时更新
void onRTCPFeedback(float loss_rate, float jitter_ms) {
    int bitrate;
    bool fec;

    if (loss_rate < 0.03f)      { bitrate = 32000; fec = false; }
    else if (loss_rate < 0.08f) { bitrate = 20000; fec = true;  }
    else if (loss_rate < 0.15f) { bitrate = 12000; fec = true;  }
    else                        { bitrate = 6000;  fec = true;  }

    m_bitrate.store(bitrate);
    m_fec.store(fec);

    opus_encoder_ctl(m_enc, OPUS_SET_BITRATE(bitrate));
    opus_encoder_ctl(m_enc, OPUS_SET_INBAND_FEC(fec ? 1 : 0));
}
```

## 9. 线程协调设计

```
Qt 主线程                          PortAudio 音频线程
────────                          ────────
UI 事件循环                        PortAudio 回调 (每 10ms)

共享变量 (std::atomic):
  m_muted         → 用户点静音
  m_speaker_vol   → 用户调音量
  m_current_vol   → 当前说话音量 (音频线程写入，Qt 定时器读取刷新 UI)
  m_bitrate       → 当前码率
  m_fec           → FEC 状态

同步策略:
  高频 (>100Hz)  → std::atomic 直接读写
  中频 (~20Hz)   → QTimer + std::atomic 读
  低频 (事件)    → Qt 信号槽跨线程 (误码通知、设备错误等)
```

## 10. MeetingDialog UI 改造

```
┌──────────────────────────────────────────────┐
│  会议室名称                          ─ □ ×   │  ← CustomTitle
├────────────┬─────────────────────────────────┤
│            │                                 │
│  参与者列表 │        视频区域（占位）            │
│            │                                 │
│  ├ 张三 🎤  │                                 │
│  ├ 李四 🔇  │                                 │
│  └ 王五 🎤  │                                 │
│            │                                 │
│  音量指示   │                                 │
│  ████░░░░  │                                 │
│            │                                 │
├────────────┴─────────────────────────────────┤
│  [🎤 静音]  [🔊音量]  [📹视频]  [❌离开会议]   │
└──────────────────────────────────────────────┘

底部控制栏:
  ├── 静音按钮 → 切换 std::atomic<bool> m_muted
  │    未静音: "🎤 静音"   静音中: "🎤🔇 取消静音" (红色高亮)
  ├── 音量滑块 → 调节扬声器音量 (QSlider)
  │    写 std::atomic<float> m_speaker_vol
  ├── 视频开关 → 占位，V2 对接
  └── 离开会议 → 已有逻辑

参与者列表新增:
  └── 每行 🎤 = 正在说话 (收到 RTP 流) / 🔇 = 静音中

音量指示条 (新增):
  QProgressBar, 绿色→黄色→红色渐变
  QTimer 每 50ms → 读 m_current_vol (原子变量) → 更新
```

## 11. 混音算法

客户端混音，将收到的所有远端成员的 PCM 叠加：

```
for (int i = 0; i < frameSize; i++) {
    float mixed = 0.0f;
    for (auto& member : remoteMembers) {
        mixed += member.pcm_buffer[i];
    }
    // 限幅防削波
    if (mixed > 1.0f)  mixed = 1.0f;
    if (mixed < -1.0f) mixed = -1.0f;
    output[i] = mixed;
}
```

## 12. 边界条件 & 错误处理

- 静音时：不发 RTP 音频帧，仍发 RTCP 报告保持会话
- DTX (断流传输)：不说话时 Opus 自动检测 VAD，大幅减少发包
- 设备断开：PortAudio 返回错误 → 通过 Qt 信号通知 UI 弹提示
- 网络断开：TCP 信令检测断开 → 自动从房间移除 → SFU 清理
- 房间销毁：最后一人离开时清理 m_roomMap + m_ssrcMap
- SFU SSRC 碰撞：服务端检测 SSRC 重复 → 通知客户端重新生成
- 序号回绕：16 位序号溢出处理 (JitterBuffer 内处理)
- FEC 开关滞后：连续 3 次 RTCP 确认丢包率稳定后才切换，防止抖动频繁切换

## 13. 开发阶段

| 阶段 | 内容 | 预估时间 |
|------|------|---------|
| 阶段 1 | 库安装 + 基础验证（PortAudio 采集播放、libopus 往返、WebRTC APM 加载） | 30 分钟 |
| 阶段 2 | 客户端音频流水线（离线 loopback：采集→3A→编码→解码→播放） | 1 小时 |
| 阶段 3 | RTP/RTCP + JitterBuffer + 码率自适应（模拟丢包测试） | 1.5 小时 |
| 阶段 4 | SFU 服务端（UDP socket + 转发 + AUDIO_REGISTER 信令） | 1 小时 |
| 阶段 5 | 联调（多人通话 + UI 对接 + 弱网模拟） | 1 小时 |
| **合计** | | **约 5 小时** |

## 14. 修改/新增文件清单

| # | 文件 | 操作 | 说明 |
|---|------|------|------|
| 1 | `client/.../videoMetting.pro` | 修改 | 新增头文件路径 + vcpkg 库链接 |
| 2 | `client/.../netapi/mediator/UdpMediator.h/.cpp` | 填充 | 对接 oRTP，收发 RTP/RTCP |
| 3 | `client/.../audio/AudioEngine.h/.cpp` | **新增** | 音频引擎核心（PortAudio 回调 + 采集播放） |
| 4 | `client/.../audio/AudioProcessor.h/.cpp` | **新增** | WebRTC 3A 处理封装 |
| 5 | `client/.../audio/AudioCodec.h/.cpp` | **新增** | Opus 编解码 + 码率自适应封装 |
| 6 | `client/.../audio/JitterBuffer.h/.cpp` | **新增** | 自写增强版 JitterBuffer |
| 7 | `client/.../audio/AudioMixer.h/.cpp` | **新增** | 多人 PCM 混音 |
| 8 | `client/.../meetingdialog.h/.cpp/.ui` | 修改 | 静音按钮、音量指示器、参与者说话状态 |
| 9 | `client/.../ckernel.h/.cpp` | 修改 | 新增音频协议映射 + 槽函数 |
| 10 | `server/include/packdef.h` | 修改 | 新增 6 个音频信令协议 |
| 11 | `server/include/clogic.h` | 修改 | RoomMember 扩展 + 4 个新增处理函数 |
| 12 | `server/src/clogic.cpp` | 修改 | 实现音频注册/注销/成员同步 + SFU 转发 |
| 13 | `server/include/block_epoll_net.h` | 修改 | UDP socket 初始化 |
| 14 | `server/src/block_epoll_net.cpp` | 修改 | epoll 注册 UDP fd |
| 15 | `client/.../netapi/net/packdef.h` | 修改 | 同步服务端新增协议 |
