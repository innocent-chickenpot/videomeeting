# 登录注册功能 实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 基于现有 C/S 框架，填充服务端和客户端的登录注册空壳函数，实现手机号+密码(SHA-256加盐)的注册和登录完整流程。

**Architecture:** 方案 A — 最小改动填充。服务端在 `CLogic::RegisterRq()` 和 `LoginRq()` 中实现数据库查询逻辑；客户端在 `LoginDialog` 中通过代码动态切换登录/注册 UI 模式，在 `CKernel` 中完善协议处理和信号槽连接。

**Tech Stack:** C++11, Qt5.11.12 (Windows 客户端), MySQL5.7 (Ubuntu 服务端), Epoll + 线程池网络框架

---

## 文件结构总览

| 文件 | 职责 | 改动类型 |
|------|------|---------|
| `server/src/TCPKernel.cpp` | 内核初始化，增加自动建表 | 修改 ~5行 |
| `server/src/clogic.cpp` | 注册和登录的业务逻辑 | 填充 ~60行 |
| `client/Demo/Demo/logindialog.h` | 登录/注册对话框头文件 | 修改 ~10行 |
| `client/Demo/Demo/logindialog.cpp` | UI 模式切换和信号发送 | 填充 ~80行 |
| `client/Demo/Demo/ckernel.h` | 客户端内核头文件 | 修改 ~5行 |
| `client/Demo/Demo/ckernel.cpp` | 协议响应处理和槽函数 | 填充 ~60行 |

---

### Task 1: 服务端 — 数据库自动建表

**文件:**
- 修改: `server/src/TCPKernel.cpp:38-48`

- [ ] **Step 1: 在 TCPKernel::Open() 中添加建表语句**

在 `m_sql->ConnectMysql(...)` 成功之后、`m_tcp = new Block_Epoll_Net` 之前，插入:

```cpp
// 自动创建 users 表（如果不存在）
const char* createTableSQL =
    "CREATE TABLE IF NOT EXISTS users ("
    "  userid   INT AUTO_INCREMENT PRIMARY KEY,"
    "  tel      VARCHAR(11) NOT NULL UNIQUE,"
    "  name     VARCHAR(40) NOT NULL,"
    "  password VARCHAR(64) NOT NULL"
    ") ENGINE=InnoDB DEFAULT CHARSET=utf8";

if (!m_sql->UpdataMysql((char*)createTableSQL)) {
    printf("Create table users Failed...\n");
    return FALSE;
}
printf("Table users ready...\n");
```

修改后的 `Open()` 函数中 MySQL 相关部分为:

```cpp
m_sql = new CMysql;
if (!m_sql->ConnectMysql(_DEF_DB_IP, _DEF_DB_USER, _DEF_DB_PWD, _DEF_DB_NAME)) {
    printf("Conncet Mysql Failed...\n");
    return FALSE;
} else {
    printf("MySql Connect Success...\n");
}

// 自动建表
const char* createTableSQL =
    "CREATE TABLE IF NOT EXISTS users ("
    "  userid   INT AUTO_INCREMENT PRIMARY KEY,"
    "  tel      VARCHAR(11) NOT NULL UNIQUE,"
    "  name     VARCHAR(40) NOT NULL,"
    "  password VARCHAR(64) NOT NULL"
    ") ENGINE=InnoDB DEFAULT CHARSET=utf8";
if (!m_sql->UpdataMysql((char*)createTableSQL)) {
    printf("Create table users Failed...\n");
    return FALSE;
}
printf("Table users ready...\n");
```

- [ ] **Step 2: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过，无错误。

---

### Task 2: 服务端 — 实现注册逻辑 RegisterRq()

**文件:**
- 修改: `server/src/clogic.cpp:12-17`

- [ ] **Step 1: 实现 CLogic::RegisterRq()**

替换现有的空函数:

```cpp
//注册
void CLogic::RegisterRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    // 解析请求体
    STRU_REGISTER_RQ* rq = (STRU_REGISTER_RQ*)szbuf;

    // 查询手机号是否已存在
    char sql[_DEF_SQLIEN] = {0};
    snprintf(sql, sizeof(sql),
        "SELECT userid FROM users WHERE tel = '%s'",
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
            "INSERT INTO users (tel, name, password) VALUES ('%s', '%s', '%s')",
            rq->tel, rq->name, rq->password);

        if (m_sql->UpdataMysql(sql)) {
            rs.result = register_success;
        } else {
            rs.result = user_is_exist; // 数据库错误，保守处理
        }
    }

    SendData(clientfd, (char*)&rs, sizeof(rs));
}
```

- [ ] **Step 2: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过。

---

### Task 3: 服务端 — 实现登录逻辑 LoginRq()

**文件:**
- 修改: `server/src/clogic.cpp:19-28`

- [ ] **Step 1: 实现 CLogic::LoginRq()**

替换现有的空函数:

```cpp
//登录
void CLogic::LoginRq(sock_fd clientfd, char* szbuf, int nlen)
{
    _DEF_COUT_FUNC_

    // 解析请求体
    STRU_LOGIN_RQ* rq = (STRU_LOGIN_RQ*)szbuf;

    // 查询匹配的手机号和密码（密码已是哈希值）
    char sql[_DEF_SQLIEN] = {0};
    snprintf(sql, sizeof(sql),
        "SELECT userid FROM users WHERE tel = '%s' AND password = '%s'",
        rq->tel, rq->password);

    list<string> lst;
    m_sql->SelectMysql(sql, 1, lst);

    STRU_LOGIN_RS rs;

    if (lst.size() > 0) {
        // 登录成功
        rs.result = login_success;
        rs.userid = atoi(lst.front().c_str());
    } else {
        // 判断是用户不存在还是密码错误
        memset(sql, 0, sizeof(sql));
        snprintf(sql, sizeof(sql),
            "SELECT userid FROM users WHERE tel = '%s'",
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
```

- [ ] **Step 2: 编译验证**

```bash
cd server/src && make
```
预期: 编译通过。

---

### Task 4: 客户端 — LoginDialog 登录/注册模式切换

**文件:**
- 修改: `client/Demo/Demo/logindialog.h`
- 修改: `client/Demo/Demo/logindialog.cpp`

- [ ] **Step 1: 修改 logindialog.h，新增成员和方法声明**

替换现有 `logindialog.h`:

```cpp
#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H

#include <QDialog>
#include <QCloseEvent>
#include <QMessageBox>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>

namespace Ui {
class LoginDialog;
}

class LoginDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LoginDialog(QWidget *parent = nullptr);
    ~LoginDialog();

signals:
    void SIG_close();
    // 登录请求: 手机号, 密码哈希
    void SIG_loginCommit(QString tel, QString passwordHash);
    // 注册请求: 手机号, 昵称, 密码哈希
    void SIG_registerCommit(QString tel, QString name, QString passwordHash);

public:
    void closeEvent(QCloseEvent *event);

private slots:
    void on_pb_commit_clicked();    // 提交按钮
    void on_pb_switch_clicked();    // 切换登录/注册

public:
    void setLoginMode();     // 切换到登录模式（public — 供 CKernel 调用）
    void setRegisterMode();  // 切换到注册模式

private:
    bool validateInput();    // 输入校验

private:
    Ui::LoginDialog *ui;

    // 模式标记
    bool m_isLoginMode;  // true=登录, false=注册

    // 动态创建的控件（注册模式使用）
    QLabel*     m_lb_name_reg;   // "昵称"标签
    QLineEdit*  m_le_name_reg;   // 昵称输入框
    QPushButton* m_pb_switch;    // 切换按钮
};

#endif // LOGINDIALOG_H
```

- [ ] **Step 2: 修改 logindialog.cpp，实现模式切换和信号发送**

替换现有 `logindialog.cpp`:

```cpp
#include "logindialog.h"
#include "ui_logindialog.h"
#include <QCryptographicHash>

LoginDialog::LoginDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::LoginDialog),
    m_isLoginMode(true)
{
    ui->setupUi(this);

    // 固定窗口大小
    this->setFixedSize(510, 300);

    // 动态创建"切换按钮"
    m_pb_switch = new QPushButton(this);
    m_pb_switch->setGeometry(10, 230, 150, 30);
    m_pb_switch->setFlat(true);
    m_pb_switch->setStyleSheet("color: #0066CC; text-decoration: underline;");
    connect(m_pb_switch, SIGNAL(clicked()), this, SLOT(on_pb_switch_clicked()));

    // 动态创建注册模式的昵称控件（初始隐藏）
    m_lb_name_reg = new QLabel(this);
    m_lb_name_reg->setGeometry(10, 80, 131, 30);
    m_lb_name_reg->setAlignment(Qt::AlignCenter);
    m_lb_name_reg->setText("昵称");
    m_lb_name_reg->hide();

    m_le_name_reg = new QLineEdit(this);
    m_le_name_reg->setGeometry(140, 80, 341, 30);
    m_le_name_reg->hide();

    // 连接提交按钮
    connect(ui->pb_commit, SIGNAL(clicked()), this, SLOT(on_pb_commit_clicked()));

    // 初始为登录模式
    setLoginMode();
}

LoginDialog::~LoginDialog()
{
    delete ui;
}

void LoginDialog::setLoginMode()
{
    m_isLoginMode = true;

    this->setWindowTitle("登录");

    ui->lb_name->setText("手机号");
    ui->lb_passwd->setText("密码");
    ui->le_passwd->setEchoMode(QLineEdit::Password);

    // 隐藏注册专属控件
    m_lb_name_reg->hide();
    m_le_name_reg->hide();

    // 切换按钮文本
    m_pb_switch->setText("没有账号？去注册");

    // 提交按钮
    ui->pb_commit->setText("登录");

    // 清空输入
    ui->le_name->clear();
    ui->le_passwd->clear();
    ui->le_name->setPlaceholderText("请输入手机号");
    ui->le_passwd->setPlaceholderText("请输入密码");
}

void LoginDialog::setRegisterMode()
{
    m_isLoginMode = false;

    this->setWindowTitle("注册");

    ui->lb_name->setText("手机号");
    ui->lb_passwd->setText("密码");

    // 显示注册专属控件
    m_lb_name_reg->show();
    m_le_name_reg->show();

    // 切换按钮文本
    m_pb_switch->setText("已有账号？去登录");

    // 提交按钮
    ui->pb_commit->setText("注册");

    // 清空输入
    ui->le_name->clear();
    ui->le_passwd->clear();
    m_le_name_reg->clear();
    ui->le_name->setPlaceholderText("请输入手机号");
    m_le_name_reg->setPlaceholderText("请输入昵称");
    ui->le_passwd->setPlaceholderText("请输入密码");
}

void LoginDialog::on_pb_switch_clicked()
{
    if (m_isLoginMode) {
        setRegisterMode();
    } else {
        setLoginMode();
    }
}

bool LoginDialog::validateInput()
{
    QString tel = ui->le_name->text().trimmed();

    // 手机号校验: 11位数字
    if (tel.isEmpty() || tel.length() != 11) {
        QMessageBox::warning(this, "提示", "请输入11位手机号");
        ui->le_name->setFocus();
        return false;
    }
    for (int i = 0; i < tel.length(); i++) {
        if (!tel[i].isDigit()) {
            QMessageBox::warning(this, "提示", "手机号只能包含数字");
            ui->le_name->setFocus();
            return false;
        }
    }

    // 密码校验: 6-20位
    QString pwd = ui->le_passwd->text();
    if (pwd.length() < 6 || pwd.length() > 20) {
        QMessageBox::warning(this, "提示", "密码长度需要6-20位");
        ui->le_passwd->setFocus();
        return false;
    }

    // 注册时额外校验昵称
    if (!m_isLoginMode) {
        QString name = m_le_name_reg->text().trimmed();
        if (name.isEmpty()) {
            QMessageBox::warning(this, "提示", "请输入昵称");
            m_le_name_reg->setFocus();
            return false;
        }
        if (name.length() > 40) {
            QMessageBox::warning(this, "提示", "昵称不能超过40个字符");
            m_le_name_reg->setFocus();
            return false;
        }
    }

    return true;
}

void LoginDialog::on_pb_commit_clicked()
{
    if (!validateInput()) return;

    QString tel = ui->le_name->text().trimmed();
    QString pwd = ui->le_passwd->text();

    // SHA-256(明文密码 + 手机号)
    QString hash = QCryptographicHash::hash(
        (pwd + tel).toUtf8(),
        QCryptographicHash::Sha256
    ).toHex();

    if (m_isLoginMode) {
        Q_EMIT SIG_loginCommit(tel, hash);
    } else {
        QString name = m_le_name_reg->text().trimmed();
        Q_EMIT SIG_registerCommit(tel, name, hash);
    }
}

void LoginDialog::closeEvent(QCloseEvent *event)
{
    if (QMessageBox::question(this, "提示", "是否关闭?")
            == QMessageBox::Yes) {
        Q_EMIT SIG_close();
    } else {
        event->ignore();
    }
}
```

- [ ] **Step 3: 编译验证**

在 Qt Creator 中编译 Demo 项目，预期: 编译通过。

---

### Task 5: 客户端 — CKernel 补充协议处理

**文件:**
- 修改: `client/Demo/Demo/ckernel.h`
- 修改: `client/Demo/Demo/ckernel.cpp`

- [ ] **Step 1: 修改 ckernel.h，新增声明**

在现有 `CKernel` 类的 `public slots:` 中已有 `slot_dealLoginRs`，再新增:

```cpp
public slots:
    // 新增 slot —— 登录/注册按钮响应
    void slot_loginCommit(QString tel, QString passwordHash);
    void slot_registerCommit(QString tel, QString name, QString passwordHash);

    // 已有，填充实现
    void slot_dealLoginRs(uint socket, char* buf, int nlen);
    // 新增 —— 注册响应处理
    void slot_dealRegisterRs(uint socket, char* buf, int nlen);
```

在 `private:` 中新增成员:

```cpp
private:
    // ...已有成员不变...
    int m_userid;  // 新增: 登录成功后保存的 userid
```

- [ ] **Step 2: 修改 ckernel.cpp，实现所有槽函数**

需要修改5处:

**2a. 补充协议映射** (在 `setNetMap()` 中添加):

```cpp
void CKernel::setNetMap()
{
    memset(m_netMap, 0, sizeof(PFUN));
    NetMap(_DEF_PACK_LOGIN_RS) = &CKernel::slot_dealLoginRs;
    NetMap(_DEF_PACK_REGISTER_RS) = &CKernel::slot_dealRegisterRs;  // 新增
}
```

**2b. 在 CKernel 构造函数中连接信号** (替换现有测试代码):

```cpp
CKernel::CKernel(QObject *parent) : QObject(parent), m_userid(0)
{
    setNetMap();
    initConfig();

    m_loginDialog = new LoginDialog;
    m_demoDialog  = new DemoDialog;

    m_client = new TcpClientMediator;
    connect(m_client, SIGNAL(SIG_ReadyData(uint,char*,int)),
            this, SLOT(slot_dealData(uint,char*,int)));

    connect(m_loginDialog, SIGNAL(SIG_close()),
            this, SLOT(slot_destroy()));

    connect(m_demoDialog, SIGNAL(SIG_close()),
            this, SLOT(slot_destroy()));

    // 新增: 连接登录/注册信号
    connect(m_loginDialog, SIGNAL(SIG_loginCommit(QString,QString)),
            this, SLOT(slot_loginCommit(QString,QString)));
    connect(m_loginDialog, SIGNAL(SIG_registerCommit(QString,QString,QString)),
            this, SLOT(slot_registerCommit(QString,QString,QString)));

    m_client->OpenNet(m_serverIP.toStdString().c_str());

    m_loginDialog->show();

    // 删除原来的测试代码（不再需要发送假登录请求）
}
```

**2c. 实现 slot_loginCommit()** (新增):

```cpp
void CKernel::slot_loginCommit(QString tel, QString passwordHash)
{
    STRU_LOGIN_RQ rq;
    strncpy(rq.tel, tel.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.password, passwordHash.toStdString().c_str(), _MAX_SIZE - 1);

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}
```

**2d. 实现 slot_registerCommit()** (新增):

```cpp
void CKernel::slot_registerCommit(QString tel, QString name, QString passwordHash)
{
    STRU_REGISTER_RQ rq;
    strncpy(rq.tel, tel.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.name, name.toStdString().c_str(), _MAX_SIZE - 1);
    strncpy(rq.password, passwordHash.toStdString().c_str(), _MAX_SIZE - 1);

    m_client->SendData(0, (char*)&rq, sizeof(rq));
}
```

**2e. 实现 slot_dealLoginRs()** (替换空函数):

```cpp
void CKernel::slot_dealLoginRs(uint socket, char* buf, int nlen)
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

**2f. 实现 slot_dealRegisterRs()** (新增):

```cpp
void CKernel::slot_dealRegisterRs(uint socket, char* buf, int nlen)
{
    STRU_REGISTER_RS* rs = (STRU_REGISTER_RS*)buf;

    if (rs->result == register_success) {
        QMessageBox::information(m_loginDialog, "注册成功", "注册成功，请登录");
        // 自动切回登录模式
        m_loginDialog->setLoginMode();
    } else {
        QMessageBox::warning(m_loginDialog, "注册失败", "该手机号已被注册");
    }
}
```

- [ ] **Step 3: 编译验证**

在 Qt Creator 中编译 Demo 项目，预期: 编译通过。

---

### Task 6: 联调验证

- [ ] **Step 1: 启动服务端**

```bash
cd server/src && ./VideoMeeting 8000
```
预期: 输出 "MySql Connect Success..."、"Table users ready..."、"event loop:server running"

- [ ] **Step 2: 启动客户端，测试注册**

启动 Qt Demo 程序 → 点击"没有账号？去注册" → 输入手机号/昵称/密码 → 点击"注册"
预期: 弹出"注册成功，请登录"

- [ ] **Step 3: 测试登录**

自动切回登录模式 → 输入手机号/密码 → 点击"登录"
预期: 登录窗口关闭，DemoDialog 显示

- [ ] **Step 4: 测试异常场景**

- 重复注册同一手机号 → 应提示"已被注册"
- 错误密码登录 → 应提示"密码错误"
- 不存在的手机号登录 → 应提示"用户不存在"

---

## 注意事项

1. **密码哈希一致性**: 客户端和服务端必须使用相同的哈希逻辑（SHA-256 + 手机号拼接）。当前设计由客户端计算哈希后发送给服务端，服务端直接比对存储值。
2. **SQL 注入**: 当前使用 `snprintf` 拼接 SQL，在正式项目中应使用参数化查询。本学习项目保持简洁。
3. **`_DEF_SQLIEN`**: 已在 `packdef.h` 中定义为 400，确保 SQL 语句不超过此长度。
4. **`setLoginMode()` 可见性**: 已在 Task 4 中声明为 `public`，CKernel 可直接调用。
