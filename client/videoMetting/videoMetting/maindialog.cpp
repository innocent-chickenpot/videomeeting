#include "maindialog.h"
#include "ui_maindialog.h"

MainDialog::MainDialog(QWidget *parent)
    : CustomMoveDialog(parent)
    , ui(new Ui::MainDialog)
{
    ui->setupUi(this);

    // 标题栏（CustomTitle 是自定义控件，代码添加）
    m_title = new CustomTitle(this);
    m_title->setFixedHeight(30);
    QString title = QString("VideoMeeting");
    m_title->setTitle(title);
    connect(m_title, SIGNAL(SIG_close()), this, SLOT(close()));

    // 重连最大化/最小化按钮到 CustomMoveDialog 的槽
    QPushButton* pbMax = m_title->findChild<QPushButton*>("pb_max");
    if (pbMax) {
        pbMax->disconnect();
        connect(pbMax, SIGNAL(clicked()), this, SLOT(slot_showMax()));
    }
    QPushButton* pbMin = m_title->findChild<QPushButton*>("pb_min");
    if (pbMin) {
        pbMin->disconnect();
        connect(pbMin, SIGNAL(clicked()), this, SLOT(slot_showMin()));
    }

    // 插入标题栏到布局顶部
    ui->verticalLayout->insertWidget(0, m_title);

    // 连接卡片按钮（Qt 的 on_ 命名规则自动连接，这里显式连接以防万一）
    connect(ui->pb_create, SIGNAL(clicked()), this, SLOT(on_pb_create_clicked()));
    connect(ui->pb_join, SIGNAL(clicked()), this, SLOT(on_pb_join_clicked()));
}

MainDialog::~MainDialog()
{
    delete ui;
}

void MainDialog::setUserInfo(QString name)
{
    ui->lb_user->setText("欢迎, " + name);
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
