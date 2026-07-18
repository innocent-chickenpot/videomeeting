# 会议房间系统大厅功能 — 设计规格文档

> 日期: 2026-07-17 | 状态: ✅ 已确认

## 1. 概述

基于现有 C/S 架构视频会议项目，在登录注册功能之上，实现视频会议房间系统的大厅功能。包括：创建房间、加入房间、退出房间。大厅采用卡片式 UI 布局，参考腾讯会议交互风格。

## 2. 核心决策

| 维度 | 决策 | 原因 |
|------|------|------|
| 房间模型 | 简化模式：创建/加入两个入口 | 大厅不显示房间列表，通过房间号加入 |
| 生命周期 | 持久房间：最后一人离开才销毁 | 创建者离开不影响房间 |
| 大厅 UI | 卡片式，两个大按钮（创建/加入） | 简洁直观 |
| 房间信息 | 名称 + 可选密码 + 系统生成 9-10 位数字房间号 | 类腾讯会议体验 |
| 房间界面 | 参与者列表 + 视频占位 + 底部控制栏 | 为后续视频对接留骨架 |
| 导航方式 | 大厅始终显示不隐藏；弹窗创建/加入；新窗口显示房间 | 多窗口模式 |
| DemoDialog | 重命名为 MainDialog | 语义化 |
| 协议 | 6 个协议（创建/加入/离开 各一对） | 完整的请求/响应模式 |
| 存储 | 服务端内存 `std::map<房间号, RoomInfo>` | 简单高效，适合学习项目 |

## 3. 整体架构

```
┌──────────────────────────────────────────────────────────────────────┐
│  客户端 (Windows / Qt5.11)                                            │
│                                                                      │
│  LoginDialog ──登录成功──▶ MainDialog (大厅，始终显示)               │
│                                │           │                         │
│                                │ 创建       │ 加入                     │
│                                ▼           ▼                         │
│                         CreateRoomDialog  JoinRoomDialog              │
│                                │           │                         │
│                                └─────┬─────┘                         │
│                                      ▼                               │
│                               MeetingDialog (新窗口)                  │
│                               ┌──────┬──────────┬──────┐             │
│                               │参与者列表│ 视频占位  │      │             │
│                               └──────┴──────────┴──────┘             │
│                               [静音] [视频] [离开会议]               │
│                                      │                               │
│  CKernel ──SendData──▶ TcpClientMediator ──TCP──▶                    │
└──────────────────────────────────────────────────────────────────────┘
                                                      │
┌──────────────────────────────────────────────────────────────────────┐
│  服务端 (Ubuntu / C++11)                                              │
│                                                                      │
│  Block_Epoll_Net ──▶ TCPKernel::DealData ──▶ CLogic                  │
│                                                     │                │
│                                              CreateRoomRq()          │
│                                              JoinRoomRq()            │
│                                              LeaveRoomRq()           │
│                                                     │                │
│                                              m_roomMap (内存)        │
│                                              map<int, RoomInfo>     │
└──────────────────────────────────────────────────────────────────────┘
```

## 4. 通信协议

### 数据包格式（不变）

```
+--------------+------------------+---------------------+
|<-- 4bytes -->|<-- 4bytes协议头 ->|<--  协议其他内容    ->|
+--------------+------------------+---------------------+
|<- packsize ->|<------------ 数据包 struct ------------>|
```

### 协议号定义

```cpp
#define _DEF_PACK_CREATE_ROOM_RQ   (_DEF_PACK_BASE + 4)  // 10004
#define _DEF_PACK_CREATE_ROOM_RS   (_DEF_PACK_BASE + 5)  // 10005
#define _DEF_PACK_JOIN_ROOM_RQ     (_DEF_PACK_BASE + 6)  // 10006
#define _DEF_PACK_JOIN_ROOM_RS     (_DEF_PACK_BASE + 7)  // 10007
#define _DEF_PACK_LEAVE_ROOM_RQ    (_DEF_PACK_BASE + 8)  // 10008
#define _DEF_PACK_LEAVE_ROOM_RS    (_DEF_PACK_BASE + 9)  // 10009
```

### 返回结果码

```cpp
// 创建房间
#define create_room_success   (1)
#define create_room_fail      (0)

// 加入房间
#define room_not_exist        (0)
#define room_password_error   (1)
#define join_room_success     (2)

// 离开房间
#define leave_room_success    (1)
```

### 4.1 创建房间请求 `STRU_CREATE_ROOM_RQ` (0x2714)

```cpp
struct STRU_CREATE_ROOM_RQ {
    PackType type;              // _DEF_PACK_CREATE_ROOM_RQ (10004)
    int userid;                 // 创建者 userid
    char roomName[_MAX_SIZE];   // 房间名称
    char password[_MAX_SIZE];   // 密码（可为空字符串）
};
```

### 4.2 创建房间响应 `STRU_CREATE_ROOM_RS` (0x2715)

```cpp
struct STRU_CREATE_ROOM_RS {
    PackType type;              // _DEF_PACK_CREATE_ROOM_RS (10005)
    int result;                 // create_room_success(1) | create_room_fail(0)
    int roomId;                 // 系统生成的 9-10 位房间号
};
```

### 4.3 加入房间请求 `STRU_JOIN_ROOM_RQ` (0x2716)

```cpp
struct STRU_JOIN_ROOM_RQ {
    PackType type;              // _DEF_PACK_JOIN_ROOM_RQ (10006)
    int userid;                 // 用户 userid
    int roomId;                 // 房间号
    char password[_MAX_SIZE];   // 密码
    char userName[_MAX_SIZE];   // 参会名称
};
```

### 4.4 加入房间响应 `STRU_JOIN_ROOM_RS` (0x2717)

```cpp
struct STRU_JOIN_ROOM_RS {
    PackType type;              // _DEF_PACK_JOIN_ROOM_RS (10007)
    int result;                 // room_not_exist(0) | room_password_error(1) | join_room_success(2)
    int roomId;                 // 加入成功时返回房间号
    char roomName[_MAX_SIZE];   // 房间名称
};
```

### 4.5 离开房间请求 `STRU_LEAVE_ROOM_RQ` (0x2718)

```cpp
struct STRU_LEAVE_ROOM_RQ {
    PackType type;              // _DEF_PACK_LEAVE_ROOM_RQ (10008)
    int userid;
    int roomId;
};
```

### 4.6 离开房间响应 `STRU_LEAVE_ROOM_RS` (0x2719)

```cpp
struct STRU_LEAVE_ROOM_RS {
    PackType type;              // _DEF_PACK_LEAVE_ROOM_RS (10009)
    int result;                 // leave_room_success(1)
};
```

## 5. 服务端设计

### 5.1 房间数据结构

```cpp
struct RoomMember {
    int userid;
    char userName[_MAX_SIZE];   // 参会名称
    sock_fd clientfd;           // 网络连接
};

struct RoomInfo {
    int roomId;                 // 房间号
    char roomName[_MAX_SIZE];   // 房间名称
    char password[_MAX_SIZE];   // 密码（空=无密码）
    int creatorId;              // 创建者 userid
    std::vector<RoomMember> members; // 当前成员列表
};
```

房间存储在 `CLogic` 的成员变量中：
```cpp
std::map<int, RoomInfo> m_roomMap;  // 房间号 → 房间信息
```

### 5.2 CreateRoomRq 流程

```
解析 STRU_CREATE_ROOM_RQ
  │
  ├─ 生成 9-10 位随机房间号（循环确保不重复）
  │
  ├─ 创建 RoomInfo，写入 roomName、password、creatorId
  │
  ├─ 将创建者作为第一个成员加入 RoomInfo.members
  │
  ├─ m_roomMap[roomId] = roomInfo
  │
  └─ 返回 STRU_CREATE_ROOM_RS { result = create_room_success, roomId = 生成的房间号 }
```

### 5.3 JoinRoomRq 流程

```
解析 STRU_JOIN_ROOM_RQ
  │
  ├─ 在 m_roomMap 中查找 roomId
  │   └─ 不存在 → 返回 STRU_JOIN_ROOM_RS { result = room_not_exist }
  │
  ├─ 验证密码（如果房间有密码）
  │   └─ 密码错误 → 返回 STRU_JOIN_ROOM_RS { result = room_password_error }
  │
  ├─ 将用户加入 RoomInfo.members
  │
  └─ 返回 STRU_JOIN_ROOM_RS { result = join_room_success, roomId, roomName }
```

### 5.4 LeaveRoomRq 流程

```
解析 STRU_LEAVE_ROOM_RQ
  │
  ├─ 从 RoomInfo.members 中移除该用户
  │
  ├─ 如果 members 为空 → 从 m_roomMap 中删除房间
  │
  └─ 返回 STRU_LEAVE_ROOM_RS { result = leave_room_success }
```

## 6. 客户端设计

### 6.1 MainDialog（原 DemoDialog，重命名）

大厅页面，登录成功后展示。使用 `CustomTitle` 标题栏。

```
┌──────────────────────────────────┐
│  VideoMeeting            ─ □ ×  │  ← CustomTitle
├──────────────────────────────────┤
│                                  │
│     👤 用户手机号（当前用户信息）   │
│                                  │
│  ┌──────────────┐ ┌─────────────┐│
│  │   ➕          │ │   🔗        ││
│  │  创建房间     │ │  加入房间    ││
│  └──────────────┘ └─────────────┘│
│                                  │
└──────────────────────────────────┘
```

- 右上角 CustomTitle（最小化、最大化、关闭）
- 两个大卡片按钮：创建房间 / 加入房间
- `setFixedSize`，不需要窗口拉伸
- 关闭 MainDialog 即退出整个程序

### 6.2 CreateRoomDialog（创建会议弹窗）

```cpp
// 继承 QDialog，模态弹窗
// 控件：
//   QLabel     "会议名称"
//   QLineEdit  房间名称输入
//   QLabel     "会议密码（可选）"
//   QLineEdit  密码输入
//   QPushButton "创建会议"
//   QPushButton "取消"
//
// 点击"创建会议" → 校验房间名非空 → SIG_createRoom(roomName, password)
// 点击"取消" → 关闭弹窗
```

### 6.3 JoinRoomDialog（加入会议弹窗）

```cpp
// 继承 QDialog，模态弹窗
// 控件：
//   QLabel     "会议号"
//   QLineEdit  房间号输入（纯数字）
//   QLabel     "会议密码（可选）"
//   QLineEdit  密码输入
//   QLabel     "您的名称"
//   QLineEdit  参会名称输入
//   QPushButton "加入会议"
//   QPushButton "取消"
//
// 点击"加入会议" → 校验会议号非空、名称为非空 → SIG_joinRoom(roomId, password, userName)
// 点击"取消" → 关闭弹窗
```

### 6.4 MeetingDialog（会议房间窗口）

```cpp
// 继承 QDialog，独立窗口，使用 CustomTitle
//
// ┌──────────────────────────────────────┐
// │  会议室名称                  ─ □ ×   │  ← CustomTitle
// ├──────────┬───────────────────────────┤
// │          │                           │
// │  参与者   │      视频区域              │
// │  列表    │      （占位）              │
// │  (QList) │                           │
// │          │                           │
// │          │                           │
// ├──────────┴───────────────────────────┤
// │  [静音]  [视频开关]  [离开会议]        │  ← 底部控制栏
// └──────────────────────────────────────┘
//
// 参与者列表：QListWidget，显示所有成员的参会名称
// 视频占位：QLabel 居中显示"视频区域（待对接）"
// 底部栏：QHBoxLayout，三个按钮
//   - 静音（功能留空，仅 UI）
//   - 视频开关（功能留空，仅 UI）
//   - 离开会议 → 发送 STRU_LEAVE_ROOM_RQ → 关闭窗口
```

### 6.5 CKernel 信号槽（新增）

```cpp
public slots:
    // 创建/加入房间按钮响应
    void slot_createRoom(QString roomName, QString password);
    void slot_joinRoom(int roomId, QString password, QString userName);

    // 协议响应处理
    void slot_dealCreateRoomRs(uint socket, char* buf, int nlen);
    void slot_dealJoinRoomRs(uint socket, char* buf, int nlen);
    void slot_dealLeaveRoomRs(uint socket, char* buf, int nlen);
```

协议映射表补充：
```cpp
NetMap(_DEF_PACK_CREATE_ROOM_RS) = &CKernel::slot_dealCreateRoomRs;
NetMap(_DEF_PACK_JOIN_ROOM_RS)   = &CKernel::slot_dealJoinRoomRs;
NetMap(_DEF_PACK_LEAVE_ROOM_RS)  = &CKernel::slot_dealLeaveRoomRs;
```

### 6.6 信号连接流程

```
MainDialog
  ├─ 卡片按钮 → 打开 CreateRoomDialog
  ├─ 卡片按钮 → 打开 JoinRoomDialog
  └─ 关闭 → slot_destroy()

CreateRoomDialog
  └─ SIG_createRoom(roomName, password) → CKernel::slot_createRoom()

JoinRoomDialog
  └─ SIG_joinRoom(roomId, password, userName) → CKernel::slot_joinRoom()

MeetingDialog
  ├─ 离开会议 → CKernel::slot_leaveRoom()
  └─ 关闭 → 发送离开请求 + 清理
```

## 7. 修改文件清单

| # | 文件 | 改动 | 说明 |
|---|------|------|------|
| 1 | `server/include/packdef.h` | 修改 | 新增 6 个协议号、结果码、协议结构体 |
| 2 | `server/include/clogic.h` | 修改 | 新增 3 个处理函数 + m_roomMap + RoomInfo 结构 |
| 3 | `server/src/clogic.cpp` | 修改 | 实现 CreateRoomRq/JoinRoomRq/LeaveRoomRq + 协议映射 |
| 4 | `client/.../demodialog.h` → `maindialog.h` | 重命名+修改 | 重命名为 MainDialog，改成大厅布局 |
| 5 | `client/.../demodialog.cpp` → `maindialog.cpp` | 重命名+修改 | 大厅逻辑实现 |
| 6 | `client/.../demodialog.ui` → `maindialog.ui` | 重命名+修改 | 大厅 UI |
| 7 | `client/.../createroomdialog.h` | 新增 | 创建会议弹窗头文件 |
| 8 | `client/.../createroomdialog.cpp` | 新增 | 创建会议弹窗逻辑 |
| 9 | `client/.../joinroomdialog.h` | 新增 | 加入会议弹窗头文件 |
| 10 | `client/.../joinroomdialog.cpp` | 新增 | 加入会议弹窗逻辑 |
| 11 | `client/.../meetingdialog.h` | 新增 | 会议房间窗口头文件 |
| 12 | `client/.../meetingdialog.cpp` | 新增 | 会议房间窗口逻辑 |
| 13 | `client/.../ckernel.h` | 修改 | 新增槽函数 + 成员变量声明 |
| 14 | `client/.../ckernel.cpp` | 修改 | 实现新槽函数 + 补充协议映射 |
| 15 | `client/.../videoMetting.pro` | 修改 | 新增源文件和头文件 |
| 16 | `client/.../netapi/net/packdef.h` | 修改 | 与客户端 packdef.h 同步新增协议 |

## 8. 边界条件 & 错误处理

- 创建房间时校验房间名称非空
- 加入房间时校验会议号非空、参会名称非空
- 房间号不存在 → 提示"会议不存在"
- 房间密码错误 → 提示"密码错误"
- 重复加入同一房间（同一 userid）→ 允许，视为重新加入（或提示已在会议中）
- 加入的房间已不存在（最后一人离开）→ 提示"会议已结束"
- 网络断开时服务端自动从所有房间中移除该 socket 对应的成员

## 9. 开发周期预估

| 步骤 | 内容 | 预计时间 |
|------|------|---------|
| 第1步 | 服务端协议定义 + 数据结构 | 10分钟 |
| 第2步 | 服务端 CreateRoomRq 实现 | 15分钟 |
| 第3步 | 服务端 JoinRoomRq 实现 | 15分钟 |
| 第4步 | 服务端 LeaveRoomRq 实现 | 10分钟 |
| 第5步 | 客户端协议同步 | 5分钟 |
| 第6步 | DemoDialog → MainDialog 重命名+改版 | 20分钟 |
| 第7步 | CreateRoomDialog 创建 | 15分钟 |
| 第8步 | JoinRoomDialog 创建 | 15分钟 |
| 第9步 | MeetingDialog 创建 | 20分钟 |
| 第10步 | CKernel 协议处理 + 信号连接 | 20分钟 |
| 第11步 | .pro 文件更新 | 5分钟 |
| 第12步 | 联调验证 | 15分钟 |
| **合计** | | **约 2.5 小时** |
