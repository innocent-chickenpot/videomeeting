# 会议房间系统大厅功能 实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在现有登录注册功能之上，实现视频会议房间系统大厅功能——创建房间、加入房间、退出房间的完整客户端/服务端流程。

**Architecture:** 最小改动填充。服务端在 CLogic 中新增 3 个处理函数，房间数据存储于内存 `std::map<int, RoomInfo>`；客户端新增 3 个对话框（CreateRoomDialog、JoinRoomDialog、MeetingDialog），重命名 DemoDialog 为 MainDialog 作为大厅，CKernel 补充新槽函数和信号连接。复用 uiapi 中的 CustomTitle 组件。

**Tech Stack:** C++11, Qt5.11.12 (Windows 客户端), MySQL5.7 + Epoll + 线程池 (Ubuntu 服务端)

---

## 文件结构总览

| 文件 | 职责 | 改动类型 |
|------|------|---------|
| `server/include/packdef.h` | 新增 6 个协议号、结果码、3 对协议结构体 | 修改 ~60行 |
| `server/include/clogic.h` | 新增 RoomInfo/RoomMember 结构、3 个处理函数声明、m_roomMap | 修改 ~30行 |
| `server/src/clogic.cpp` | 实现 CreateRoomRq/JoinRoomRq/LeaveRoomRq + 协议映射 | 修改 ~120行 |
| `client/.../netapi/net/packdef.h` | 与客户端同步新增协议定义 | 修改 ~60行 |
| `client/.../createroomdialog.h` | 创建会议弹窗头文件 | 新增 ~35行 |
| `client/.../createroomdialog.cpp` | 创建会议弹窗实现 | 新增 ~70行 |
| `client/.../joinroomdialog.h` | 加入会议弹窗头文件 | 新增 ~40行 |
| `client/.../joinroomdialog.cpp` | 加入会议弹窗实现 | 新增 ~90行 |
| `client/.../demodialog.h` → `maindialog.h` | 重命名为 MainDialog，大厅布局 | 重命名+修改 |
| `client/.../demodialog.cpp` → `maindialog.cpp` | 大厅逻辑实现 | 重命名+修改 |
| `client/.../demodialog.ui` → `maindialog.ui` | 大厅 UI 基底 | 重命名+修改 |
| `client/.../meetingdialog.h` | 会议房间窗口头文件 | 新增 ~45行 |
| `client/.../meetingdialog.cpp` | 会议房间窗口实现 | 新增 ~130行 |
| `client/.../ckernel.h` | 新增槽函数声明 + 成员变量 + include | 修改 ~30行 |
| `client/.../ckernel.cpp` | 实现所有新槽函数 + 协议映射 + 信号连接 | 修改 ~100行 |
| `client/.../videoMetting.pro` | 新增源文件/头文件 + uiapi 集成 | 修改 ~15行 |

---

### Task 1: 服务端 — 协议定义 (packdef.h)

**文件:**
- 修改: `server/include/packdef.h`

- [ ] **Step 1: 新增协议号和结果码**

在 `#define login_success (2)` 之后追加:

```cpp
// ------------------ 房间相关协议 ------------------
// 创建房间
#define _DEF_PACK_CREATE_ROOM_RQ   (_DEF_PACK_BASE + 4)  // 10004
#define _DEF_PACK_CREATE_ROOM_RS   (_DEF_PACK_BASE + 5)  // 10005
// 加入房间
#define _DEF_PACK_JOIN_ROOM_RQ     (_DEF_PACK_BASE + 6)  // 10006
#define _DEF_PACK_JOIN_ROOM_RS     (_DEF_PACK_BASE + 7)  // 10007
// 离开房间
#define _DEF_PACK_LEAVE_ROOM_RQ    (_DEF_PACK_BASE + 8)  // 10008
#define _DEF_PACK_LEAVE_ROOM_RS    (_DEF_PACK_BASE + 9)  // 10009

// 创建房间结果
#define create_room_success   (1)
#define create_room_fail      (0)

// 加入房间结果
#define room_not_exist        (0)
#define room_password_error   (1)
#define join_room_success     (2)

// 离开房间结果
#define leave_room_success    (1)
```

- [ ] **Step 2: 新增协议结构体**

在文件末尾 `}STRU_LOGIN_RS;` 之后追加:

```cpp
// 创建房间请求
typedef struct STRU_CREATE_ROOM_RQ
{
    STRU_CREATE_ROOM_RQ():type(_DEF_PACK_CREATE_ROOM_RQ), userid(0)
    {
        memset(roomName, 0, sizeof(roomName));
        memset(password, 0, sizeof(password));
    }
    PackType type;
    int userid;
    char roomName[_MAX_SIZE];
    char password[_MAX_SIZE];
}STRU_CREATE_ROOM_RQ;

// 创建房间响应
typedef struct STRU_CREATE_ROOM_RS
{
    STRU_CREATE_ROOM_RS(): type(_DEF_PACK_CREATE_ROOM_RS), result(create_room_success), roomId(0)
    {
    }
    PackType type;
    int result;
    int roomId;
}STRU_CREATE_ROOM_RS;

// 加入房间请求
typedef struct STRU_JOIN_ROOM_RQ
{
    STRU_JOIN_ROOM_RQ():type(_DEF_PACK_JOIN_ROOM_RQ), userid(0), roomId(0)
    {
        memset(password, 0, sizeof(password));
        memset(userName, 0, sizeof(userName));
    }
    PackType type;
    int userid;
    int roomId;
    char password[_MAX_SIZE];
    char userName[_MAX_SIZE];
}STRU_JOIN_ROOM_RQ;

// 加入房间响应
typedef struct STRU_JOIN_ROOM_RS
{
    STRU_JOIN_ROOM_RS(): type(_DEF_PACK_JOIN_ROOM_RS), result(join_room_success), roomId(0)
    {
        memset(roomName, 0, sizeof(roomName));
    }
    PackType type;
    int result;
    int roomId;
    char roomName[_MAX_SIZE];
}STRU_JOIN_ROOM_RS;

// 离开房间请求
typedef struct STRU_LEAVE_ROOM_RQ
{
    STRU_LEAVE_ROOM_RQ():type(_DEF_PACK_LEAVE_ROOM_RQ), userid(0), roomId(0)
    {
    }
    PackType type;
    int userid;
    int roomId;
}STRU_LEAVE_ROOM_RQ;

// 离开房间响应
typedef struct STRU_LEAVE_ROOM_RS
{
    STRU_LEAVE_ROOM_RS(): type(_DEF_PACK_LEAVE_ROOM_RS), result(leave_room_success)
    {
    }
    PackType type;
    int result;
}STRU_LEAVE_ROOM_RS;
```

- [ ] **Step 3: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过。

---

### Task 2: 服务端 — CLogic 头文件 (clogic.h)

**文件:**
- 修改: `server/include/clogic.h`

- [ ] **Step 1: 替换整个 clogic.h**

```cpp
#ifndef CLOGIC_H
#define CLOGIC_H

#include"TCPKernel.h"
#include<vector>

// 房间成员信息
struct RoomMember {
    int userid;
    char userName[_MAX_SIZE];
    sock_fd clientfd;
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
    /*******************************************/

    // 生成不重复的 9-10 位房间号
    int generateRoomId();

public:
    // 房间映射表: 房间号 → 房间信息
    std::map<int, RoomInfo> m_roomMap;

private:
    TcpKernel* m_pKernel;
    CMysql * m_sql;
    Block_Epoll_Net * m_tcp;
};

#endif // CLOGIC_H
```

- [ ] **Step 2: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过（可能有链接警告，新函数尚未实现）。

---

### Task 3: 服务端 — 实现 CreateRoomRq (clogic.cpp)

**文件:**
- 修改: `server/src/clogic.cpp`

- [ ] **Step 1: 更新 setNetPackMap() 补充协议映射**

将现有 `setNetPackMap()`:

```cpp
void CLogic::setNetPackMap()
{
    NetPackMap(_DEF_PACK_REGISTER_RQ)    = &CLogic::RegisterRq;
    NetPackMap(_DEF_PACK_LOGIN_RQ)       = &CLogic::LoginRq;
}
```

替换为:

```cpp
void CLogic::setNetPackMap()
{
    NetPackMap(_DEF_PACK_REGISTER_RQ)    = &CLogic::RegisterRq;
    NetPackMap(_DEF_PACK_LOGIN_RQ)       = &CLogic::LoginRq;
    NetPackMap(_DEF_PACK_CREATE_ROOM_RQ) = &CLogic::CreateRoomRq;
    NetPackMap(_DEF_PACK_JOIN_ROOM_RQ)   = &CLogic::JoinRoomRq;
    NetPackMap(_DEF_PACK_LEAVE_ROOM_RQ)  = &CLogic::LeaveRoomRq;
}
```

- [ ] **Step 2: 在文件末尾追加 generateRoomId() 和 CreateRoomRq()**

在 `LoginRq` 函数结束后追加:

```cpp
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

    printf("Room created: roomId=%d, name=%s, creator=%d\n",
        roomId, rq->roomName, rq->userid);

    STRU_CREATE_ROOM_RS rs;
    rs.result = create_room_success;
    rs.roomId = roomId;

    SendData(clientfd, (char*)&rs, sizeof(rs));
}
```

- [ ] **Step 3: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过。

---

### Task 4: 服务端 — 实现 JoinRoomRq + LeaveRoomRq (clogic.cpp)

**文件:**
- 修改: `server/src/clogic.cpp`（在 CreateRoomRq 之后追加）

- [ ] **Step 1: 追加 JoinRoomRq() 实现**

```cpp
// 加入房间
void CLogic::JoinRoomRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    STRU_JOIN_ROOM_RQ* rq = (STRU_JOIN_ROOM_RQ*)szbuf;

    STRU_JOIN_ROOM_RS rs;

    auto it = m_roomMap.find(rq->roomId);
    if (it == m_roomMap.end()) {
        rs.result = room_not_exist;
        rs.roomId = 0;
        memset(rs.roomName, 0, sizeof(rs.roomName));
        SendData(clientfd, (char*)&rs, sizeof(rs));
        return;
    }

    RoomInfo& room = it->second;

    if (strlen(room.password) > 0) {
        if (strcmp(room.password, rq->password) != 0) {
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

    printf("User %d joined room %d, total: %zu\n",
        rq->userid, rq->roomId, room.members.size());

    rs.result = join_room_success;
    rs.roomId = room.roomId;
    strncpy(rs.roomName, room.roomName, _MAX_SIZE - 1);

    SendData(clientfd, (char*)&rs, sizeof(rs));
}
```

- [ ] **Step 2: 追加 LeaveRoomRq() 实现**

```cpp
// 离开房间
void CLogic::LeaveRoomRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    STRU_LEAVE_ROOM_RQ* rq = (STRU_LEAVE_ROOM_RQ*)szbuf;

    STRU_LEAVE_ROOM_RS rs;

    auto it = m_roomMap.find(rq->roomId);
    if (it == m_roomMap.end()) {
        rs.result = leave_room_success;
        SendData(clientfd, (char*)&rs, sizeof(rs));
        return;
    }

    RoomInfo& room = it->second;

    for (auto memberIt = room.members.begin(); memberIt != room.members.end(); ++memberIt) {
        if (memberIt->userid == rq->userid) {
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

    rs.result = leave_room_success;
    SendData(clientfd, (char*)&rs, sizeof(rs));
}
```

- [ ] **Step 3: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过。

---

### Task 5: 客户端 — 同步协议定义 (packdef.h)

**文件:**
- 修改: `client/videoMetting/videoMetting/netapi/net/packdef.h`

- [ ] **Step 1: 追加协议号和结果码**

在现有 `#define login_success (2)` 之后追加:

```cpp
// ------------------ 房间相关协议 ------------------
#define _DEF_PACK_CREATE_ROOM_RQ	(_DEF_PACK_BASE + 4)  // 10004
#define _DEF_PACK_CREATE_ROOM_RS	(_DEF_PACK_BASE + 5)  // 10005
#define _DEF_PACK_JOIN_ROOM_RQ		(_DEF_PACK_BASE + 6)  // 10006
#define _DEF_PACK_JOIN_ROOM_RS		(_DEF_PACK_BASE + 7)  // 10007
#define _DEF_PACK_LEAVE_ROOM_RQ		(_DEF_PACK_BASE + 8)  // 10008
#define _DEF_PACK_LEAVE_ROOM_RS		(_DEF_PACK_BASE + 9)  // 10009

// 创建房间结果
#define create_room_success		(1)
#define create_room_fail		(0)

// 加入房间结果
#define room_not_exist			(0)
#define room_password_error		(1)
#define join_room_success		(2)

// 离开房间结果
#define leave_room_success		(1)
```

- [ ] **Step 2: 追加协议结构体**

在文件末尾 `}STRU_LOGIN_RS;` 之后追加:

```cpp
// 创建房间请求
typedef struct STRU_CREATE_ROOM_RQ
{
	STRU_CREATE_ROOM_RQ():type(_DEF_PACK_CREATE_ROOM_RQ), userid(0)
	{
		memset(roomName, 0, sizeof(roomName));
		memset(password, 0, sizeof(password));
	}
	PackType type;
	int userid;
	char roomName[_MAX_SIZE];
	char password[_MAX_SIZE];
}STRU_CREATE_ROOM_RQ;

// 创建房间响应
typedef struct STRU_CREATE_ROOM_RS
{
	STRU_CREATE_ROOM_RS(): type(_DEF_PACK_CREATE_ROOM_RS), result(create_room_success), roomId(0)
	{
	}
	PackType type;
	int result;
	int roomId;
}STRU_CREATE_ROOM_RS;

// 加入房间请求
typedef struct STRU_JOIN_ROOM_RQ
{
	STRU_JOIN_ROOM_RQ():type(_DEF_PACK_JOIN_ROOM_RQ), userid(0), roomId(0)
	{
		memset(password, 0, sizeof(password));
		memset(userName, 0, sizeof(userName));
	}
	PackType type;
	int userid;
	int roomId;
	char password[_MAX_SIZE];
	char userName[_MAX_SIZE];
}STRU_JOIN_ROOM_RQ;

// 加入房间响应
typedef struct STRU_JOIN_ROOM_RS
{
	STRU_JOIN_ROOM_RS(): type(_DEF_PACK_JOIN_ROOM_RS), result(join_room_success), roomId(0)
	{
		memset(roomName, 0, sizeof(roomName));
	}
	PackType type;
	int result;
	int roomId;
	char roomName[_MAX_SIZE];
}STRU_JOIN_ROOM_RS;

// 离开房间请求
typedef struct STRU_LEAVE_ROOM_RQ
{
	STRU_LEAVE_ROOM_RQ():type(_DEF_PACK_LEAVE_ROOM_RQ), userid(0), roomId(0)
	{
	}
	PackType type;
	int userid;
	int roomId;
}STRU_LEAVE_ROOM_RQ;

// 离开房间响应
typedef struct STRU_LEAVE_ROOM_RS
{
	STRU_LEAVE_ROOM_RS(): type(_DEF_PACK_LEAVE_ROOM_RS), result(leave_room_success)
	{
	}
	PackType type;
	int result;
}STRU_LEAVE_ROOM_RS;
```

- [ ] **Step 3: 在 Qt Creator 中编译验证**

预期: 编译通过（仅 packdef.h 变更，不影响现有代码）。

---

### Task 6: 客户端 — CreateRoomDialog 创建

**文件:**
- 创建: `client/videoMetting/videoMetting/createroomdialog.h`
- 创建: `client/videoMetting/videoMetting/createroomdialog.cpp`

- [ ] **Step 1: 创建 createroomdialog.h**

```cpp
#ifndef CREATEROOMDIALOG_H
#define CREATEROOMDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>

class CreateRoomDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CreateRoomDialog(QWidget *parent = nullptr);
    ~CreateRoomDialog();

signals:
    void SIG_createRoom(QString roomName, QString password);

private slots:
    void on_pb_create_clicked();
    void on_pb_cancel_clicked();

private:
    QLabel*     m_lb_name;
    QLineEdit*  m_le_name;
    QLabel*     m_lb_password;
    QLineEdit*  m_le_password;
    QPushButton* m_pb_create;
    QPushButton* m_pb_cancel;
};

#endif // CREATEROOMDIALOG_H
```

- [ ] **Step 2: 创建 createroomdialog.cpp**

```cpp
#include "createroomdialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>

CreateRoomDialog::CreateRoomDialog(QWidget *parent)
    : QDialog(parent)
{
    this->setWindowTitle("创建会议");
    this->setFixedSize(360, 220);
    this->setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);

    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(10);
    mainLayout->setContentsMargins(20, 20, 20, 20);

    m_lb_name = new QLabel("会议名称", this);
    m_le_name = new QLineEdit(this);
    m_le_name->setPlaceholderText("请输入会议名称");
    mainLayout->addWidget(m_lb_name);
    mainLayout->addWidget(m_le_name);

    m_lb_password = new QLabel("会议密码（可选）", this);
    m_le_password = new QLineEdit(this);
    m_le_password->setPlaceholderText("留空则表示无密码");
    mainLayout->addWidget(m_lb_password);
    mainLayout->addWidget(m_le_password);

    QHBoxLayout* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    m_pb_cancel = new QPushButton("取消", this);
    m_pb_create = new QPushButton("创建会议", this);
    m_pb_create->setStyleSheet(
        "background-color: #1890FF; color: white; padding: 6px 16px; border-radius: 4px;");
    m_pb_cancel->setStyleSheet("padding: 6px 16px;");

    btnLayout->addWidget(m_pb_cancel);
    btnLayout->addWidget(m_pb_create);
    mainLayout->addLayout(btnLayout);

    connect(m_pb_create, SIGNAL(clicked()), this, SLOT(on_pb_create_clicked()));
    connect(m_pb_cancel, SIGNAL(clicked()), this, SLOT(on_pb_cancel_clicked()));
}

CreateRoomDialog::~CreateRoomDialog() {}

void CreateRoomDialog::on_pb_cancel_clicked()
{
    this->reject();
}

void CreateRoomDialog::on_pb_create_clicked()
{
    QString name = m_le_name->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, "提示", "请输入会议名称");
        m_le_name->setFocus();
        return;
    }
    if (name.length() > 40) {
        QMessageBox::warning(this, "提示", "会议名称不能超过40个字符");
        m_le_name->setFocus();
        return;
    }
    QString pwd = m_le_password->text().trimmed();
    if (pwd.length() > 40) {
        QMessageBox::warning(this, "提示", "密码不能超过40个字符");
        m_le_password->setFocus();
        return;
    }
    Q_EMIT SIG_createRoom(name, pwd);
    this->accept();
}
```

- [ ] **Step 3: 编译验证**

在 Qt Creator 中编译，预期: 编译通过。

---

### Task 7: 客户端 — JoinRoomDialog 创建

**文件:**
- 创建: `client/videoMetting/videoMetting/joinroomdialog.h`
- 创建: `client/videoMetting/videoMetting/joinroomdialog.cpp`

- [ ] **Step 1: 创建 joinroomdialog.h**

```cpp
#ifndef JOINROOMDIALOG_H
#define JOINROOMDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>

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
    QLabel*     m_lb_roomId;
    QLineEdit*  m_le_roomId;
    QLabel*     m_lb_password;
    QLineEdit*  m_le_password;
    QLabel*     m_lb_userName;
    QLineEdit*  m_le_userName;
    QPushButton* m_pb_join;
    QPushButton* m_pb_cancel;
};

#endif // JOINROOMDIALOG_H
```

- [ ] **Step 2: 创建 joinroomdialog.cpp**

```cpp
#include "joinroomdialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>

JoinRoomDialog::JoinRoomDialog(QWidget *parent)
    : QDialog(parent)
{
    this->setWindowTitle("加入会议");
    this->setFixedSize(360, 280);
    this->setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);

    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(10);
    mainLayout->setContentsMargins(20, 20, 20, 20);

    m_lb_roomId = new QLabel("会议号", this);
    m_le_roomId = new QLineEdit(this);
    m_le_roomId->setPlaceholderText("请输入会议号");
    mainLayout->addWidget(m_lb_roomId);
    mainLayout->addWidget(m_le_roomId);

    m_lb_password = new QLabel("会议密码（可选）", this);
    m_le_password = new QLineEdit(this);
    m_le_password->setPlaceholderText("若无密码可不填");
    mainLayout->addWidget(m_lb_password);
    mainLayout->addWidget(m_le_password);

    m_lb_userName = new QLabel("您的名称", this);
    m_le_userName = new QLineEdit(this);
    m_le_userName->setPlaceholderText("请输入您在会议中显示的名称");
    mainLayout->addWidget(m_lb_userName);
    mainLayout->addWidget(m_le_userName);

    QHBoxLayout* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    m_pb_cancel = new QPushButton("取消", this);
    m_pb_join = new QPushButton("加入会议", this);
    m_pb_join->setStyleSheet(
        "background-color: #1890FF; color: white; padding: 6px 16px; border-radius: 4px;");
    m_pb_cancel->setStyleSheet("padding: 6px 16px;");

    btnLayout->addWidget(m_pb_cancel);
    btnLayout->addWidget(m_pb_join);
    mainLayout->addLayout(btnLayout);

    connect(m_pb_join, SIGNAL(clicked()), this, SLOT(on_pb_join_clicked()));
    connect(m_pb_cancel, SIGNAL(clicked()), this, SLOT(on_pb_cancel_clicked()));
}

JoinRoomDialog::~JoinRoomDialog() {}

void JoinRoomDialog::on_pb_cancel_clicked()
{
    this->reject();
}

void JoinRoomDialog::on_pb_join_clicked()
{
    QString idStr = m_le_roomId->text().trimmed();
    if (idStr.isEmpty()) {
        QMessageBox::warning(this, "提示", "请输入会议号");
        m_le_roomId->setFocus();
        return;
    }
    bool ok = false;
    int roomId = idStr.toInt(&ok);
    if (!ok || roomId <= 0) {
        QMessageBox::warning(this, "提示", "会议号必须为有效数字");
        m_le_roomId->setFocus();
        return;
    }
    QString userName = m_le_userName->text().trimmed();
    if (userName.isEmpty()) {
        QMessageBox::warning(this, "提示", "请输入您的名称");
        m_le_userName->setFocus();
        return;
    }
    if (userName.length() > 40) {
        QMessageBox::warning(this, "提示", "名称不能超过40个字符");
        m_le_userName->setFocus();
        return;
    }
    QString pwd = m_le_password->text().trimmed();
    Q_EMIT SIG_joinRoom(roomId, pwd, userName);
    this->accept();
}
```

- [ ] **Step 3: 在 Qt Creator 中编译验证**

预期: 编译通过。

---

### Task 8: 客户端 — DemoDialog → MainDialog 重命名 + 大厅 UI

**文件:**
- 重命名: `demodialog.h` → `maindialog.h`
- 重命名: `demodialog.cpp` → `maindialog.cpp`
- 重命名: `demodialog.ui` → `maindialog.ui`
- 修改: `maindialog.h`, `maindialog.cpp`, `maindialog.ui`

> 注意: 在 Qt Creator 中关闭项目，在文件系统中完成重命名，再重新打开项目。

- [ ] **Step 1: 在文件系统中重命名文件**

```
demodialog.h   → maindialog.h
demodialog.cpp → maindialog.cpp
demodialog.ui  → maindialog.ui
```

- [ ] **Step 2: 修改 maindialog.h**

```cpp
#ifndef MAINDIALOG_H
#define MAINDIALOG_H

#include <QDialog>
#include <QCloseEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QLabel>
#include "customtitle.h"

namespace Ui {
class MainDialog;
}

class MainDialog : public QDialog
{
    Q_OBJECT

public:
    explicit MainDialog(QWidget *parent = nullptr);
    ~MainDialog();

signals:
    void SIG_close();
    void SIG_createRoom();
    void SIG_joinRoom();

public:
    void closeEvent(QCloseEvent *event);
    void setUserInfo(QString tel);

private slots:
    void on_pb_create_clicked();
    void on_pb_join_clicked();

private:
    Ui::MainDialog *ui;

    CustomTitle*  m_title;
    QLabel*       m_lb_user;
    QPushButton*  m_pb_create;
    QPushButton*  m_pb_join;

    void initUI();
};

#endif // MAINDIALOG_H
```

- [ ] **Step 3: 修改 maindialog.ui**

将内容替换为:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>MainDialog</class>
 <widget class="QDialog" name="MainDialog">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>520</width>
    <height>380</height>
   </rect>
  </property>
  <property name="windowTitle">
   <string>VideoMeeting</string>
  </property>
 </widget>
 <resources/>
 <connections/>
</ui>
```

- [ ] **Step 4: 修改 maindialog.cpp**

```cpp
#include "maindialog.h"
#include "ui_maindialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFont>

MainDialog::MainDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::MainDialog)
{
    ui->setupUi(this);

    m_title = NULL;
    m_lb_user = NULL;
    m_pb_create = NULL;
    m_pb_join = NULL;

    initUI();
}

MainDialog::~MainDialog()
{
    delete ui;
}

void MainDialog::initUI()
{
    // CustomTitle 会自动将父窗口设为无边框
    m_title = new CustomTitle(this);
    m_title->setGeometry(0, 0, this->width(), 30);
    QString title = QString("VideoMeeting");
    m_title->setTitle(title);
    connect(m_title, SIGNAL(SIG_close()), this, SLOT(close()));

    // 用户信息
    m_lb_user = new QLabel(this);
    m_lb_user->setGeometry(30, 60, 460, 40);
    m_lb_user->setAlignment(Qt::AlignCenter);
    m_lb_user->setStyleSheet("font-size: 16px; color: #333;");
    m_lb_user->setText("欢迎使用 VideoMeeting");

    // 创建房间卡片
    m_pb_create = new QPushButton(this);
    m_pb_create->setGeometry(50, 140, 180, 140);
    m_pb_create->setText("➕\n创建房间");
    m_pb_create->setStyleSheet(
        "QPushButton {"
        "  background-color: #1890FF; color: white; font-size: 18px;"
        "  border-radius: 12px; border: none;"
        "}"
        "QPushButton:hover { background-color: #40A9FF; }"
        "QPushButton:pressed { background-color: #096DD9; }"
    );
    connect(m_pb_create, SIGNAL(clicked()), this, SLOT(on_pb_create_clicked()));

    // 加入房间卡片
    m_pb_join = new QPushButton(this);
    m_pb_join->setGeometry(290, 140, 180, 140);
    m_pb_join->setText("🔗\n加入房间");
    m_pb_join->setStyleSheet(
        "QPushButton {"
        "  background-color: #52C41A; color: white; font-size: 18px;"
        "  border-radius: 12px; border: none;"
        "}"
        "QPushButton:hover { background-color: #73D13D; }"
        "QPushButton:pressed { background-color: #389E0D; }"
    );
    connect(m_pb_join, SIGNAL(clicked()), this, SLOT(on_pb_join_clicked()));

    this->setFixedSize(this->width(), this->height());
}

void MainDialog::setUserInfo(QString tel)
{
    m_lb_user->setText("欢迎, " + tel);
}

void MainDialog::on_pb_create_clicked()
{
    Q_EMIT SIG_createRoom();
}

void MainDialog::on_pb_join_clicked()
{
    Q_EMIT SIG_joinRoom();
}

void MainDialog::closeEvent(QCloseEvent *event)
{
    if (QMessageBox::question(this, "提示", "是否退出程序?")
            == QMessageBox::Yes) {
        Q_EMIT SIG_close();
    } else {
        event->ignore();
    }
}
```

- [ ] **Step 5: 在 Qt Creator 中编译验证**

在 Task 12 更新 .pro 后编译。当前步骤手动验证文件内容正确即可。

---

### Task 9: 客户端 — MeetingDialog 创建

**文件:**
- 创建: `client/videoMetting/videoMetting/meetingdialog.h`
- 创建: `client/videoMetting/videoMetting/meetingdialog.cpp`

- [ ] **Step 1: 创建 meetingdialog.h**

```cpp
#ifndef MEETINGDIALOG_H
#define MEETINGDIALOG_H

#include <QDialog>
#include <QCloseEvent>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include "customtitle.h"

class MeetingDialog : public QDialog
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

public:
    void closeEvent(QCloseEvent *event);

private slots:
    void on_pb_leave_clicked();

private:
    CustomTitle*  m_title;
    QListWidget*  m_participantList;
    QLabel*       m_videoPlaceholder;
    QPushButton*  m_pb_mute;
    QPushButton*  m_pb_video;
    QPushButton*  m_pb_leave;
    int           m_roomId;
    int           m_userid;

    void initUI();
};

#endif // MEETINGDIALOG_H
```

- [ ] **Step 2: 创建 meetingdialog.cpp**

```cpp
#include "meetingdialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QMessageBox>

MeetingDialog::MeetingDialog(QWidget *parent)
    : QDialog(parent)
    , m_title(NULL)
    , m_participantList(NULL)
    , m_videoPlaceholder(NULL)
    , m_pb_mute(NULL)
    , m_pb_video(NULL)
    , m_pb_leave(NULL)
    , m_roomId(0)
    , m_userid(0)
{
    this->resize(900, 600);
    initUI();
}

MeetingDialog::~MeetingDialog() {}

void MeetingDialog::initUI()
{
    QVBoxLayout* outerLayout = new QVBoxLayout(this);
    outerLayout->setSpacing(0);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    // 标题栏
    m_title = new CustomTitle(this);
    m_title->setGeometry(0, 0, this->width(), 30);
    QString title = QString("会议室");
    m_title->setTitle(title);
    connect(m_title, SIGNAL(SIG_close()), this, SLOT(on_pb_leave_clicked()));

    QWidget* titleSpacer = new QWidget(this);
    titleSpacer->setFixedHeight(30);
    outerLayout->addWidget(titleSpacer);

    // 中间区域
    QSplitter* splitter = new QSplitter(Qt::Horizontal, this);

    m_participantList = new QListWidget(this);
    m_participantList->setMinimumWidth(180);
    m_participantList->setMaximumWidth(250);
    m_participantList->setStyleSheet(
        "QListWidget { background-color: #F5F5F5; border: 1px solid #E8E8E8; }"
        "QListWidget::item { padding: 8px; font-size: 14px; }"
    );

    QLabel* participantLabel = new QLabel("参与者 (0)", this);
    participantLabel->setStyleSheet("font-size: 13px; color: #666; padding: 4px;");

    QWidget* leftPanel = new QWidget(this);
    QVBoxLayout* leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(0);
    leftLayout->addWidget(participantLabel);
    leftLayout->addWidget(m_participantList);

    m_videoPlaceholder = new QLabel(this);
    m_videoPlaceholder->setAlignment(Qt::AlignCenter);
    m_videoPlaceholder->setText("视频区域\n（待对接）");
    m_videoPlaceholder->setStyleSheet(
        "background-color: #1A1A2E; color: #AAA; font-size: 24px; border-radius: 8px;"
    );
    m_videoPlaceholder->setMinimumSize(400, 350);

    splitter->addWidget(leftPanel);
    splitter->addWidget(m_videoPlaceholder);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 4);

    outerLayout->addWidget(splitter, 1);

    // 底部控制栏
    QWidget* bottomBar = new QWidget(this);
    bottomBar->setFixedHeight(60);
    bottomBar->setStyleSheet("background-color: #FAFAFA; border-top: 1px solid #E8E8E8;");

    QHBoxLayout* bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(20, 10, 20, 10);
    bottomLayout->addStretch();

    m_pb_mute = new QPushButton("静音", this);
    m_pb_mute->setStyleSheet(
        "QPushButton { padding: 8px 20px; border-radius: 4px; border: 1px solid #D9D9D9; background: white; }"
        "QPushButton:hover { border-color: #1890FF; color: #1890FF; }"
    );
    bottomLayout->addWidget(m_pb_mute);
    bottomLayout->addSpacing(10);

    m_pb_video = new QPushButton("视频", this);
    m_pb_video->setStyleSheet(
        "QPushButton { padding: 8px 20px; border-radius: 4px; border: 1px solid #D9D9D9; background: white; }"
        "QPushButton:hover { border-color: #1890FF; color: #1890FF; }"
    );
    bottomLayout->addWidget(m_pb_video);
    bottomLayout->addSpacing(10);

    m_pb_leave = new QPushButton("离开会议", this);
    m_pb_leave->setStyleSheet(
        "QPushButton { padding: 8px 20px; border-radius: 4px; background-color: #FF4D4F; color: white; border: none; }"
        "QPushButton:hover { background-color: #FF7875; }"
    );
    connect(m_pb_leave, SIGNAL(clicked()), this, SLOT(on_pb_leave_clicked()));
    bottomLayout->addWidget(m_pb_leave);
    bottomLayout->addStretch();

    outerLayout->addWidget(bottomBar);
}

void MeetingDialog::setRoomInfo(int roomId, QString roomName)
{
    m_roomId = roomId;
    QString title = roomName + " (" + QString::number(roomId) + ")";
    m_title->setTitle(title);
}

void MeetingDialog::setUserId(int userid)
{
    m_userid = userid;
}

int MeetingDialog::getUserId()
{
    return m_userid;
}

void MeetingDialog::on_pb_leave_clicked()
{
    Q_EMIT SIG_leaveRoom(m_userid, m_roomId);
}

void MeetingDialog::closeEvent(QCloseEvent *event)
{
    if (m_roomId > 0 && m_userid > 0) {
        Q_EMIT SIG_leaveRoom(m_userid, m_roomId);
    }
    Q_EMIT SIG_close();
    event->accept();
}
```

- [ ] **Step 3: 在 Qt Creator 中编译验证**

在 Task 12 更新 .pro 后编译。

---

### Task 10: 客户端 — CKernel 头文件更新

**文件:**
- 修改: `client/videoMetting/videoMetting/ckernel.h`

- [ ] **Step 1: 替换 ckernel.h**

```cpp
#ifndef CKERNEL_H
#define CKERNEL_H

#include <QObject>
#include "logindialog.h"
#include "maindialog.h"
#include "createroomdialog.h"
#include "joinroomdialog.h"
#include "meetingdialog.h"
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
};

#endif // CKERNEL_H
```

- [ ] **Step 2: 编译验证**

在 Task 12 更新 .pro 后编译。

---

### Task 11: 客户端 — CKernel 实现

**文件:**
- 修改: `client/videoMetting/videoMetting/ckernel.cpp`

本任务需要修改 8 处。以下按顺序列出每一步。

- [ ] **Step 1: 更新 setNetMap() — 补充 3 条协议映射**

将 setNetMap():

```cpp
void CKernel::setNetMap()
{
    memset( m_netMap , 0 , sizeof(PFUN ));

    NetMap(_DEF_PACK_LOGIN_RS) = &CKernel::slot_dealLoginRs;
    NetMap(_DEF_PACK_REGISTER_RS) = &CKernel::slot_dealRegisterRs;
}
```

替换为:

```cpp
void CKernel::setNetMap()
{
    memset( m_netMap , 0 , sizeof(PFUN ));

    NetMap(_DEF_PACK_LOGIN_RS)      = &CKernel::slot_dealLoginRs;
    NetMap(_DEF_PACK_REGISTER_RS)   = &CKernel::slot_dealRegisterRs;
    NetMap(_DEF_PACK_CREATE_ROOM_RS) = &CKernel::slot_dealCreateRoomRs;
    NetMap(_DEF_PACK_JOIN_ROOM_RS)  = &CKernel::slot_dealJoinRoomRs;
    NetMap(_DEF_PACK_LEAVE_ROOM_RS) = &CKernel::slot_dealLeaveRoomRs;
}
```

- [ ] **Step 2: 更新构造函数**

将现有构造函数:

```cpp
CKernel::CKernel(QObject *parent) : QObject(parent), m_userid(0)
{
    //设置协议映射关系
    setNetMap();
    initConfig();

    m_loginDialog   = new LoginDialog;
    m_demoDialog    = new DemoDialog;

    m_client        = new TcpClientMediator;
    connect( m_client , SIGNAL(SIG_ReadyData(uint,char*,int))
             , this , SLOT( slot_dealData(uint,char*,int)) );

    connect( m_loginDialog , SIGNAL(SIG_close())
             ,this , SLOT(slot_destroy()) );

    connect( m_loginDialog , SIGNAL(SIG_loginCommit(QString,QString))
             ,this , SLOT(slot_loginCommit(QString,QString)) );

    connect( m_loginDialog , SIGNAL(SIG_registerCommit(QString,QString,QString))
             ,this , SLOT(slot_registerCommit(QString,QString,QString)) );

    connect( m_demoDialog , SIGNAL(SIG_close())
             ,this , SLOT(slot_destroy()) );

    m_client->OpenNet( m_serverIP.toStdString().c_str() );

    m_loginDialog->show();

}
```

替换为:

```cpp
CKernel::CKernel(QObject *parent) : QObject(parent), m_userid(0)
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

    m_loginDialog->show();

}
```

- [ ] **Step 3: 更新 slot_destroy() — m_demoDialog → m_mainDialog + 新增成员清理**

将 slot_destroy():

```cpp
void CKernel::slot_destroy()
{
    qDebug() << __func__;

    if( m_loginDialog ){
        m_loginDialog->hide(); //不写close 不然会触发关闭事件会死循环
        delete m_loginDialog; m_loginDialog = NULL;
    }
    if( m_demoDialog ){
        m_demoDialog->hide();
        delete m_demoDialog; m_demoDialog = NULL;
    }
    if( m_client ){
        m_client->CloseNet();
        delete m_client; m_client = NULL;
    }
}
```

替换为:

```cpp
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
```

- [ ] **Step 4: 更新 slot_loginCommit() — 保存 m_tel**

将 slot_loginCommit():

```cpp
void CKernel::slot_loginCommit(QString tel, QString passwordHash)
{
    STRU_LOGIN_RQ rq;
    strncpy(rq.tel, tel.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.password, passwordHash.toStdString().c_str(), _MAX_SIZE - 1);

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}
```

替换为:

```cpp
void CKernel::slot_loginCommit(QString tel, QString passwordHash)
{
    m_tel = tel;  // 保存手机号，登录成功后传给 MainDialog

    STRU_LOGIN_RQ rq;
    strncpy(rq.tel, tel.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.password, passwordHash.toStdString().c_str(), _MAX_SIZE - 1);

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}
```

- [ ] **Step 5: 更新 slot_dealLoginRs() — m_demoDialog → m_mainDialog**

将 slot_dealLoginRs():

```cpp
void CKernel::slot_dealLoginRs(uint socket, char *buf, int nlen)
{
    STRU_LOGIN_RS* rs = (STRU_LOGIN_RS*)buf;

    if (rs->result == login_success) {
        m_userid = rs->userid;

        m_loginDialog->hide();
        m_demoDialog->show();

        qDebug() << "Login success, userid:" << m_userid;
    } else if (rs->result == password_error) {
        QMessageBox::warning(m_loginDialog, "登录失败", "密码错误");
    } else {
        QMessageBox::warning(m_loginDialog, "登录失败", "用户不存在");
    }
}
```

替换为:

```cpp
void CKernel::slot_dealLoginRs(uint socket, char *buf, int nlen)
{
    STRU_LOGIN_RS* rs = (STRU_LOGIN_RS*)buf;

    if (rs->result == login_success) {
        m_userid = rs->userid;

        m_loginDialog->hide();
        m_mainDialog->setUserInfo(m_tel);
        m_mainDialog->show();

        qDebug() << "Login success, userid:" << m_userid;
    } else if (rs->result == password_error) {
        QMessageBox::warning(m_loginDialog, "登录失败", "密码错误");
    } else {
        QMessageBox::warning(m_loginDialog, "登录失败", "用户不存在");
    }
}
```

- [ ] **Step 6: 在文件末尾追加 6 个新槽函数实现**

在 `slot_clientSendData` 之前追加:

```cpp
// ========== 房间相关槽函数 ==========

// 打开创建房间弹窗
void CKernel::slot_showCreateRoomDialog()
{
    if (!m_createRoomDialog) {
        m_createRoomDialog = new CreateRoomDialog(m_mainDialog);
        connect(m_createRoomDialog, SIGNAL(SIG_createRoom(QString,QString)),
                this, SLOT(slot_createRoom(QString,QString)));
    }
    m_createRoomDialog->exec();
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
    STRU_CREATE_ROOM_RS* rs = (STRU_CREATE_ROOM_RS*)buf;

    if (rs->result == create_room_success) {
        // 创建成功 → 打开会议窗口
        if (!m_meetingDialog) {
            m_meetingDialog = new MeetingDialog;
            connect(m_meetingDialog, SIGNAL(SIG_leaveRoom(int,int)),
                    this, SLOT(slot_leaveRoom(int,int)));
        }
        m_meetingDialog->setUserId(m_userid);
        m_meetingDialog->setRoomInfo(rs->roomId, "会议室");
        m_meetingDialog->show();

        QMessageBox::information(m_mainDialog, "创建成功",
            QString("会议已创建，房间号: %1").arg(rs->roomId));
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
    STRU_LEAVE_ROOM_RQ rq;
    rq.userid = userid;
    rq.roomId = roomId;

    m_client->SendData(0, (char*)&rq, sizeof(rq));

    // 直接关闭会议窗口
    if (m_meetingDialog) {
        m_meetingDialog->hide();
    }
}
```

- [ ] **Step 7: 编译验证**

在 Task 12 更新 .pro 后编译。

---

### Task 12: 客户端 — .pro 文件更新 + uiapi 集成

**文件:**
- 修改: `client/videoMetting/videoMetting/videoMetting.pro`

- [ ] **Step 1: 替换 .pro 文件**

```qmake
QT       += core gui

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11

SOURCES += \
    ckernel.cpp \
    logindialog.cpp \
    main.cpp \
    maindialog.cpp \
    createroomdialog.cpp \
    joinroomdialog.cpp \
    meetingdialog.cpp

HEADERS += \
    ckernel.h \
    logindialog.h \
    maindialog.h \
    createroomdialog.h \
    joinroomdialog.h \
    meetingdialog.h

FORMS += \
    logindialog.ui \
    maindialog.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

include(./netapi/netapi.pri)
include(../../uiapi/uiapi/uiapi.pri)

INCLUDEPATH += ./netapi/
INCLUDEPATH += ../../uiapi/uiapi/
```

- [ ] **Step 2: 在 Qt Creator 中完整编译验证**

执行: Qt Creator → Build → Rebuild All
预期: 编译通过，无错误。

---

### Task 13: 服务端编译验证

- [ ] **Step 1: 完整编译服务端**

```bash
cd server/src && make clean && make
```
预期: 编译通过，无任何错误或警告。

- [ ] **Step 2: 启动服务端**

```bash
./VideoMeeting 8000
```
预期输出:
```
MySql Connect Success...
Table t_user ready...
event loop
server running
```

---

### Task 14: 联调验证

- [ ] **Step 1: 启动服务端** (Ubuntu)

```bash
cd server/src && ./VideoMeeting 8000
```

- [ ] **Step 2: 启动客户端，测试完整流程** (Windows Qt Creator)

```
1. 登录 → MainDialog 显示，显示 "欢迎, <手机号>"
2. 点击"创建房间" → CreateRoomDialog 弹出
   - 输入会议名称 → 点击创建 → 弹出"创建成功，房间号: xxxxxxxxxx"
   - MeetingDialog 打开，显示房间号和会议室名
3. 点击"离开会议" → MeetingDialog 关闭
4. 在大厅点击"加入房间" → JoinRoomDialog 弹出
   - 输入刚创建的房间号、参会名称
   - 点击加入 → MeetingDialog 打开
5. 异常测试:
   - 加入不存在的房间号 → "会议不存在或已结束"
   - 创建有密码的房间，用错误密码加入 → "密码错误"
```

- [ ] **Step 2: 验证服务端日志**

预期服务端输出:
```
clientfd:5CreateRoomRq
Room created: roomId=xxxxxxxxx, name=测试会议, creator=1
clientfd:5JoinRoomRq
User 1 joined room xxxxxxxxx, total: 1
clientfd:5LeaveRoomRq
User 1 left room xxxxxxxxx, remaining: 0
Room xxxxxxxxx deleted (empty)
```

---

## 注意事项

1. **文件重命名**: DemoDialog → MainDialog 涉及 3 个文件的物理重命名（.h/.cpp/.ui），建议在 Qt Creator 关闭状态下操作，完成后重新打开项目。
2. **uiapi 集成**: .pro 文件通过 `include(../../uiapi/uiapi/uiapi.pri)` 引入，确保 CustomTitle 和 CustomMoveDialog 可编译。
3. **CustomTitle 行为**: CustomTitle 构造时自动将 `parentWidget()` 设为无边框（`FramelessWindowHint`），因此 MainDialog 和 MeetingDialog 只需在构造函数末尾添加 CustomTitle 子控件即可实现无边框可拖拽窗口。
4. **一次只开一个房间**: 当前设计 m_meetingDialog 为单例，同一时间只能在一个会议房间中。
5. **参与列表**: MeetingDialog 中的参与者列表目前仅显示静态标签"参与者 (0)"，后续版本可实现服务端推送成员变更通知来动态更新。
