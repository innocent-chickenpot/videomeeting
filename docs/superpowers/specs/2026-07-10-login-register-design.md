# 登录注册功能 — 设计规格文档

> 日期: 2026-07-10 | 状态: ✅ 已确认

## 1. 概述

基于现有 C/S 架构的视频会议项目，实现手机号+密码的登录和注册功能。复用已有网络框架、协议定义、数据库封装和 UI 组件，采用最小改动策略（方案 A）填充现有空壳函数。

## 2. 技术决策

| 维度 | 决策 | 原因 |
|------|------|------|
| 登录方式 | 手机号(tel) + 密码 | 保持现有协议设计 |
| 注册 UI | 同一对话框切换登录/注册 | 不改 .ui 文件，代码动态切换 |
| 密码安全 | SHA-256 + 手机号做盐值 | 客户端 Qt 内置 QCryptographicHash::Sha256，零额外依赖；服务端用 MySQL SHA2() |
| 输入校验 | 仅客户端校验 | 快速实现 |
| 用户表 | userid, tel, name, password 四字段 | 够用就好 |
| 登录成功后 | 关闭登录窗口，显示 DemoDialog | 后续作为大厅入口 |
| 架构策略 | 方案 A — 最小改动填充 | 不改现有框架，只填充空函数 |

## 3. 整体架构

```
┌─────────────────────────────────────────────────────────────────┐
│  客户端 (Windows / Qt5.11)                                      │
│                                                                 │
│  LoginDialog ──信号──▶ CKernel ──SendData──▶ TcpClientMediator  │
│     ▲                    │  ▲                       │           │
│     │                    │  │                       │           │
│     └── SIG_close        │  └── SIG_ReadyData       │           │
│                          │                          │           │
│  登录成功 → show()       │  slot_dealLoginRs()      │           │
│  DemoDialog              │  slot_dealRegisterRs()   │           │
└──────────────────────────┼──────────────────────────┼───────────┘
                           │                     TCP Socket
                           │                          │
┌──────────────────────────┼──────────────────────────┼───────────┐
│  服务端 (Ubuntu / C++11) │                          │           │
│                          ▼                          ▼           │
│  Block_Epoll_Net ──▶ TCPKernel::DealData ──▶ CLogic             │
│                          │                          │           │
│                    协议映射表                    RegisterRq()    │
│                    m_NetPackMap                  LoginRq()       │
│                                                     │           │
│                                                     ▼           │
│                                                  CMysql          │
│                                                     │           │
│                                                     ▼           │
│                                              MySQL5.7 (wechat)  │
└─────────────────────────────────────────────────────────────────┘
```

## 4. 通信协议（已有，不变）

### 数据包格式

```
+--------------+------------------+---------------------+
|<-- 4bytes -->|<-- 4bytes协议头 ->|<--  协议其他内容    ->|
+--------------+------------------+---------------------+
|<- packsize ->|<------------ 数据包 struct ------------>|
```

### 注册请求 `STRU_REGISTER_RQ` (0x2710)

```cpp
struct STRU_REGISTER_RQ {
    PackType type;        // _DEF_PACK_REGISTER_RQ (10000)
    char tel[_MAX_SIZE];  // 手机号
    char name[_MAX_SIZE]; // 昵称
    char password[_MAX_SIZE]; // SHA-256(明文密码 + 手机号)
};
```

### 注册响应 `STRU_REGISTER_RS` (0x2711)

```cpp
struct STRU_REGISTER_RS {
    PackType type;   // _DEF_PACK_REGISTER_RS (10001)
    int result;      // user_is_exist(0) | register_success(1)
};
```

### 登录请求 `STRU_LOGIN_RQ` (0x2712)

```cpp
struct STRU_LOGIN_RQ {
    PackType type;        // _DEF_PACK_LOGIN_RQ (10002)
    char tel[_MAX_SIZE];  // 手机号
    char password[_MAX_SIZE]; // SHA-256(明文密码 + 手机号)
};
```

### 登录响应 `STRU_LOGIN_RS` (0x2713)

```cpp
struct STRU_LOGIN_RS {
    PackType type;   // _DEF_PACK_LOGIN_RS (10003)
    int result;      // user_not_exist(0) | password_error(1) | login_success(2)
    int userid;      // 登录成功时返回用户ID
};
```

## 5. 数据库设计

```sql
CREATE TABLE IF NOT EXISTS users (
    userid   INT AUTO_INCREMENT PRIMARY KEY,
    tel      VARCHAR(11) NOT NULL UNIQUE,
    name     VARCHAR(40) NOT NULL,
    password VARCHAR(64) NOT NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
```

建表语句在 `TCPKernel::Open()` 中自动执行，无需手动操作。

## 6. 服务端设计

### 6.1 RegisterRq 流程

```
解析 STRU_REGISTER_RQ
  │
  ├─ SELECT userid FROM users WHERE tel = rq.tel
  │   └─ 有结果 → 返回 STRU_REGISTER_RS { result = user_is_exist(0) }
  │
  └─ 无结果 → INSERT INTO users (tel, name, password) VALUES (rq.tel, rq.name, rq.password)
      └─ 返回 STRU_REGISTER_RS { result = register_success(1) }
```

### 6.2 LoginRq 流程

```
解析 STRU_LOGIN_RQ
  │
  └─ SELECT userid FROM users WHERE tel = rq.tel AND password = rq.password
      ├─ 无结果 → SELECT userid FROM users WHERE tel = rq.tel
      │   ├─ 有结果 → 返回 STRU_LOGIN_RS { result = password_error(1) }
      │   └─ 无结果 → 返回 STRU_LOGIN_RS { result = user_not_exist(0) }
      │
      └─ 有结果 → 返回 STRU_LOGIN_RS { result = login_success(2), userid = 查到的userid }
```

> **注意**: 密码哈希在客户端完成（SHA-256 + 手机号盐值），服务端不处理明文密码。

## 7. 客户端设计

### 7.1 LoginDialog 双模式切换（纯代码，不改 .ui）

现有 `.ui` 控件: `le_name`, `le_passwd`, `lb_name`, `lb_passwd`, `pb_commit`

| 元素 | 登录模式 | 注册模式 |
|------|---------|---------|
| `lb_name` 文本 | "手机号" | "手机号" |
| `le_name` | 输入手机号 | 输入手机号 |
| `lb_passwd` 文本 | "密码" | "昵称" |
| `le_passwd` | 输入密码(隐藏) | 输入昵称(可见) |
| 动态密码 Label | 隐藏 | 显示"密码" |
| 动态密码输入框 | 隐藏 | 显示(隐藏模式) |
| `pb_commit` 文本 | "登录" | "注册" |
| `pb_switch`(动态) | "没有账号？去注册" | "已有账号？去登录" |

注册模式下隐藏 `lb_passwd`，动态创建昵称 Label 和昵称输入框替代原有密码字段位置；再动态创建密码 Label 和密码输入框。

### 7.2 CKernel 信号槽

```cpp
// 登录按钮 → 发送 STRU_LOGIN_RQ
void slot_loginCommit();    // 新增

// 注册按钮 → 发送 STRU_REGISTER_RQ
void slot_registerCommit(); // 新增

// 处理登录响应（已有声明，需填充）
void slot_dealLoginRs(uint socket, char* buf, int nlen);

// 处理注册响应（新增）
void slot_dealRegisterRs(uint socket, char* buf, int nlen); // 新增
```

协议映射表补充：
```cpp
NetMap(_DEF_PACK_REGISTER_RS) = &CKernel::slot_dealRegisterRs;
```

## 8. 修改文件清单

| # | 文件 | 改动 | 说明 |
|---|------|------|------|
| 1 | `server/src/TCPKernel.cpp` | 修改 | `Open()` 中自动建表 |
| 2 | `server/src/clogic.cpp` | 填充 | 实现 `RegisterRq()`, `LoginRq()` |
| 3 | `client/Demo/Demo/logindialog.h` | 修改 | 新增模式切换成员变量和方法 |
| 4 | `client/Demo/Demo/logindialog.cpp` | 填充 | 登录/注册 UI 切换逻辑、信号发送 |
| 5 | `client/Demo/Demo/ckernel.h` | 修改 | 新增 `slot_dealRegisterRs`、登录/注册槽函数声明 |
| 6 | `client/Demo/Demo/ckernel.cpp` | 填充 | 实现所有槽函数、补充协议映射 |

## 9. 边界条件 & 错误处理

- 登录/注册前校验手机号为11位数字，密码长度6-20位
- 注册时校验昵称非空
- 网络断开时客户端自动重连（已有框架支持）
- 数据库操作失败时服务端返回错误（通过 result 字段）

## 10. 开发周期

| 阶段 | 内容 | 预计时间 |
|------|------|---------|
| 第1步 | 服务端数据库建表 | 5分钟 |
| 第2步 | 服务端 RegisterRq 实现 | 15分钟 |
| 第3步 | 服务端 LoginRq 实现 | 10分钟 |
| 第4步 | 客户端 LoginDialog UI 切换 | 20分钟 |
| 第5步 | 客户端 CKernel 协议处理 | 15分钟 |
| 第6步 | 联调验证 | 10分钟 |
| **合计** | | **约75分钟** |
