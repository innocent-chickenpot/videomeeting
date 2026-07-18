# VideoMeeting 项目 — Claude 指令

## 项目概述

基于 C/S 架构的视频会议系统，功能类似腾讯会议。客户端 Windows + Qt5.11.12，服务端 Ubuntu + C++11，数据库 MySQL5.7。

## 核心规则（必须遵守）

### 1. 每次编码前必须读取项目文档

在执行任何编码、修改或实现操作之前，**必须**首先读取以下项目文档：

1. `docs/superpowers/specs/` — 所有设计规格文档（spec）
2. `docs/superpowers/plans/` — 所有实现计划文档（plan）
3. 对应的现有源代码文件

> **原因**: 保证每次操作都基于最新的设计决策和实现计划，避免偏离已确认的架构方案。

### 2. 操作流程

```
读取 spec 文档 → 读取 plan 文档 → 读取相关源代码 → 执行编码 → 验证
```

### 3. 项目文件结构

```
D:\Study\videoMeeting\
├── client/                          # 客户端 (Windows, Qt5.11.12)
│   ├── videoMetting/videoMetting/    # 主应用程序
│   │   ├── ckernel.h/.cpp          # 客户端内核（单例，协议映射）
│   │   ├── logindialog.h/.cpp/.ui  # 登录/注册对话框
│   │   ├── demodialog.h/.cpp/.ui   # 大厅/主窗口
│   │   ├── main.cpp                # 入口
│   │   └── netapi/                 # 网络 API
│   │       ├── mediator/           # 中介层 (INetMediator, TcpClientMediator)
│   │       └── net/                # 网络层 (INet, TcpClient, packdef.h)
│   ├── md5/md5/                    # MD5 工具类（备用）
│   ├── uiapi/uiapi/                # 自定义 UI 组件（可拖拽窗口等）
│   └── 素材/                       # 图片素材
│
├── server/                          # 服务端 (Ubuntu, C++11)
│   ├── include/                    # 头文件
│   │   ├── packdef.h               # 协议定义（与客户端一致）
│   │   ├── TCPKernel.h             # 内核（单例，协议分发）
│   │   ├── clogic.h                # 业务逻辑层
│   │   ├── block_epoll_net.h       # Epoll 网络层 + 线程池
│   │   ├── Mysql.h                 # MySQL 数据库封装
│   │   ├── Thread_pool.h           # 线程池
│   │   └── err_str.h               # 错误处理
│   └── src/                        # 源文件 + makefile
│
└── docs/superpowers/               # 项目文档
    ├── specs/                      # 设计规格文档
    └── plans/                      # 实现计划文档
```

### 4. 关键技术栈

- **协议**: 自定义二进制协议，`[4字节长度] + [协议结构体]`，通过 PackType 分发
- **密码**: SHA-256(明文密码 + 手机号)，客户端计算哈希，服务端比对
- **网络**: 服务端 Epoll LT 模式 + EPOLLONESHOT + 线程池；客户端 Windows Socket 异步接收线程
- **数据库**: MySQL5.7，数据库名 `wechat`，用户 `root`，密码 `colin123`
- **协议号范围**: `_DEF_PACK_BASE(10000)` ~ `_DEF_PACK_BASE + _DEF_PACK_COUNT(100)`

### 5. 当前进度

- [x] 服务端网络框架 (block_epoll_net)
- [x] 服务端数据库封装 (CMysql)
- [x] 服务端协议映射框架 (TCPKernel + CLogic)
- [x] 客户端网络框架 (TcpClient + Mediator)
- [x] 客户端基础 UI (LoginDialog, DemoDialog)
- [x] 登录注册设计文档 (spec)
- [x] 登录注册实现计划 (plan)
- [x] 服务端登录注册逻辑实现 (2026-07-10)
- [x] 客户端登录注册 UI 完善 (2026-07-10)
- [ ] 联调验证（需 Ubuntu 编译服务端 + Windows Qt 编译客户端）

###6.关键说明

在每次回答问题前，必须加上壮壮，你好
