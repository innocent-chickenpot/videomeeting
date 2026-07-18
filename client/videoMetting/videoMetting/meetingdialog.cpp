#include "meetingdialog.h"
#include "ui_meetingdialog.h"
#include <QPainter>
#include <QPushButton>
#include <QMessageBox>

MeetingDialog::MeetingDialog(QWidget *parent)
    : CustomMoveDialog(parent)
    , ui(new Ui::MeetingDialog)
    , m_title(NULL)
    , m_roomId(0)
    , m_userid(0)
    , m_volumeBar(nullptr)
    , m_audioTimer(nullptr)
    , m_isMuted(false)
    , m_pCurrentVolume(nullptr)
{
    ui->setupUi(this);
    this->setMinimumSize(700, 450);

    // 标题栏（代码添加，因为需要 CustomTitle 自定义控件）
    m_title = new CustomTitle(this);
    m_title->setFixedHeight(30);
    QString title = QString("会议室");
    m_title->setTitle(title);
    connect(m_title, SIGNAL(SIG_close()), this, SLOT(on_pb_leave_clicked()));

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

    // 将标题栏插入到主布局的最顶部
    ui->outerLayout->insertWidget(0, m_title);

    // 离开按钮信号连接
    // 注意: pb_mute 的 clicked() 由 Qt auto-connect 处理
    //       (槽名 on_pb_mute_clicked 匹配 connectSlotsByName 规则)
    //       不要再次显式 connect，否则会触发两次
    connect(ui->pb_leave, SIGNAL(clicked()), this, SLOT(on_pb_leave_clicked()));

    // 音量指示器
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
    ui->leftLayout->addWidget(m_volumeBar);

    // 音频定时器
    m_audioTimer = new QTimer(this);
    connect(m_audioTimer, SIGNAL(timeout()), this, SLOT(on_audioTimer_timeout()));

    // 初始化静音按钮为麦克风图标样式
    updateMuteButton();
}

MeetingDialog::~MeetingDialog()
{
    delete ui;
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

void MeetingDialog::on_pb_mute_clicked()
{
    m_isMuted = !m_isMuted;
    updateMuteButton();
    Q_EMIT SIG_muteChanged(m_isMuted);
}

void MeetingDialog::updateMuteButton()
{
    // --- 用 QPainter 绘制麦克风图标 ---
    int iconSize = 24;
    QPixmap pix(iconSize, iconSize);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 图标颜色：静音时白色，正常时深灰
    QColor iconColor = m_isMuted ? Qt::white : QColor("#333333");
    p.setPen(QPen(iconColor, 2.0, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(iconColor);

    // 1) 话筒头 — 竖胶囊矩形
    int bw = 8, bh = 14;   // 宽 8px, 高 14px
    int bx = (iconSize - bw) / 2, by = 1;
    p.drawRoundedRect(bx, by, bw, bh, bw / 2, bw / 2);

    // 2) 支架 — U 形弧线
    QPainterPath stand;
    int sx = bx - 3, sy = by + bh + 1;
    stand.moveTo(sx, sy);
    stand.quadTo(bx + bw / 2, sy + 5, bx + bw + 3, sy);
    stand.lineTo(bx + bw + 3, sy + 3);
    stand.quadTo(bx + bw / 2, sy + 8, sx, sy + 3);
    stand.closeSubpath();
    p.drawPath(stand);

    // 3) 静音时画斜杠
    if (m_isMuted) {
        p.setPen(QPen(iconColor, 2.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(2, 5, iconSize - 2, iconSize - 5);
    }

    p.end();

    // --- 应用到按钮 ---
    ui->pb_mute->setIcon(QIcon(pix));
    ui->pb_mute->setIconSize(QSize(iconSize, iconSize));
    ui->pb_mute->setText("");                    // 纯图标，无文字
    ui->pb_mute->setToolTip(m_isMuted ? "取消静音" : "静音");

    // 按钮尺寸设为正方形，适配图标
    ui->pb_mute->setFixedSize(50, 50);

    if (m_isMuted) {
        ui->pb_mute->setStyleSheet(
            "QPushButton {"
            "  background-color: #FF4D4F; border: none; border-radius: 25px;"
            "}"
            "QPushButton:hover { background-color: #FF7875; }"
        );
    } else {
        ui->pb_mute->setStyleSheet(
            "QPushButton {"
            "  background-color: white; border: 1px solid #D9D9D9; border-radius: 25px;"
            "}"
            "QPushButton:hover { border-color: #1890FF; }"
        );
    }
}

void MeetingDialog::on_audioTimer_timeout()
{
    if (m_pCurrentVolume) {
        float vol = m_pCurrentVolume->load();
        int pct = (int)(vol * 100.0f);
        if (pct > 100) pct = 100;
        m_volumeBar->setValue(pct);
    }
}

void MeetingDialog::startAudioTimer()
{
    if (m_audioTimer) m_audioTimer->start(50);
}

void MeetingDialog::stopAudioTimer()
{
    if (m_audioTimer) m_audioTimer->stop();
}
