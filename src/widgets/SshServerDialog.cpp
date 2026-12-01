#include "SshServerDialog.h"

#include "services/SshService.h"
#include "styles/FluentStyle.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIconEngine>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <utility>

namespace
{

enum class DialogIcon {
    ShieldCheck,
    Key,
    Lock,
    EyeOpen,
    EyeClosed,
    Document,
    Pulse,
    Info
};

class DialogVectorIconEngine final : public QIconEngine
{
public:
    explicit DialogVectorIconEngine(DialogIcon kind)
        : m_kind(kind)
    {
    }

    void paint(QPainter *painter,
               const QRect &rect,
               QIcon::Mode mode,
               QIcon::State state) override
    {
        if (!painter || rect.isEmpty()) {
            return;
        }

        const QPalette pal = qApp ? qApp->palette() : QPalette();
        QColor ink = pal.color(QPalette::WindowText);
        if (mode == QIcon::Disabled) {
            ink = pal.color(QPalette::Disabled, QPalette::WindowText);
        } else if (state == QIcon::On || mode == QIcon::Selected) {
            ink = pal.color(QPalette::Link);
        } else if (m_kind == DialogIcon::EyeOpen || m_kind == DialogIcon::EyeClosed) {
            ink = pal.color(QPalette::ButtonText);
        } else if (m_kind == DialogIcon::Info) {
            ink = pal.color(QPalette::Link);
        }

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const qreal extent = qMin(rect.width(), rect.height());
        const qreal offsetX = rect.x() + (rect.width() - extent) / 2.0;
        const qreal offsetY = rect.y() + (rect.height() - extent) / 2.0;
        painter->translate(offsetX, offsetY);
        painter->scale(extent / 16.0, extent / 16.0);

        QPen pen(ink, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);

        switch (m_kind) {
        case DialogIcon::ShieldCheck: {
            QPainterPath shield;
            shield.moveTo(8.0, 2.0);
            shield.lineTo(13.0, 4.0);
            shield.lineTo(13.0, 7.8);
            shield.quadTo(13.0, 11.4, 8.0, 14.0);
            shield.quadTo(3.0, 11.4, 3.0, 7.8);
            shield.lineTo(3.0, 4.0);
            shield.closeSubpath();
            painter->drawPath(shield);

            QPainterPath check;
            check.moveTo(5.6, 8.1);
            check.lineTo(7.3, 9.8);
            check.lineTo(10.6, 6.4);
            painter->drawPath(check);
            break;
        }
        case DialogIcon::Key: {
            painter->drawEllipse(QPointF(5.5, 8.0), 2.7, 2.7);
            painter->drawLine(QPointF(8.2, 8.0), QPointF(14.0, 8.0));
            painter->drawLine(QPointF(12.2, 8.0), QPointF(12.2, 10.4));
            painter->drawLine(QPointF(10.2, 8.0), QPointF(10.2, 9.8));
            break;
        }
        case DialogIcon::Lock: {
            painter->drawRoundedRect(QRectF(3.0, 7.0, 10.0, 6.6), 1.6, 1.6);
            QPainterPath shackle;
            shackle.moveTo(5.4, 7.0);
            shackle.lineTo(5.4, 5.2);
            shackle.arcTo(QRectF(5.4, 2.6, 5.2, 5.2), 180.0, -180.0);
            shackle.lineTo(10.6, 7.0);
            painter->drawPath(shackle);
            break;
        }
        case DialogIcon::EyeOpen: {
            QPainterPath eye;
            eye.moveTo(1.8, 8.0);
            eye.quadTo(8.0, 2.8, 14.2, 8.0);
            eye.quadTo(8.0, 13.2, 1.8, 8.0);
            painter->drawPath(eye);
            painter->drawEllipse(QPointF(8.0, 8.0), 1.8, 1.8);
            break;
        }
        case DialogIcon::EyeClosed: {
            QPainterPath eye;
            eye.moveTo(1.8, 8.0);
            eye.quadTo(8.0, 2.8, 14.2, 8.0);
            eye.quadTo(8.0, 13.2, 1.8, 8.0);
            painter->drawPath(eye);
            painter->drawLine(QPointF(2.8, 13.2), QPointF(13.2, 2.8));
            break;
        }
        case DialogIcon::Document: {
            QPainterPath doc;
            doc.moveTo(3.2, 2.2);
            doc.lineTo(9.4, 2.2);
            doc.lineTo(12.8, 5.6);
            doc.lineTo(12.8, 13.0);
            doc.quadTo(12.8, 13.8, 12.0, 13.8);
            doc.lineTo(3.2, 13.8);
            doc.quadTo(2.4, 13.8, 2.4, 13.0);
            doc.lineTo(2.4, 3.0);
            doc.quadTo(2.4, 2.2, 3.2, 2.2);
            painter->drawPath(doc);
            painter->drawLine(QPointF(9.2, 2.4), QPointF(9.2, 5.8));
            painter->drawLine(QPointF(9.2, 5.8), QPointF(12.6, 5.8));
            painter->drawLine(QPointF(5.0, 8.8), QPointF(10.2, 8.8));
            painter->drawLine(QPointF(5.0, 11.2), QPointF(8.6, 11.2));
            break;
        }
        case DialogIcon::Pulse: {
            QPainterPath pulse;
            pulse.moveTo(2.0, 8.2);
            pulse.lineTo(4.8, 8.2);
            pulse.lineTo(6.4, 4.0);
            pulse.lineTo(9.2, 12.2);
            pulse.lineTo(11.0, 8.2);
            pulse.lineTo(14.0, 8.2);
            painter->drawPath(pulse);
            break;
        }
        case DialogIcon::Info: {
            painter->drawEllipse(QPointF(8.0, 8.0), 5.8, 5.8);
            painter->drawLine(QPointF(8.0, 7.2), QPointF(8.0, 11.2));
            painter->setPen(Qt::NoPen);
            painter->setBrush(ink);
            painter->drawEllipse(QPointF(8.0, 5.0), 0.85, 0.85);
            break;
        }
        }

        painter->restore();
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize &size,
                         QIcon::Mode mode,
                         QIcon::State state,
                         qreal scale) override
    {
        const qreal effectiveScale = (scale > 0.0) ? scale : 1.0;
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        const QSize logicalSize = size.isValid() ? size : QSize(16, 16);
        const QSize pixelSize(qMax(1, qRound(logicalSize.width() * effectiveScale)),
                              qMax(1, qRound(logicalSize.height() * effectiveScale)));
#else
        const QSize pixelSize = size.isValid() ? size : QSize(16, 16);
        const QSize logicalSize(qMax(1, qRound(pixelSize.width() / effectiveScale)),
                                qMax(1, qRound(pixelSize.height() / effectiveScale)));
#endif
        QPixmap pm(pixelSize);
        pm.fill(Qt::transparent);
        pm.setDevicePixelRatio(effectiveScale);
        QPainter painter(&pm);
        paint(&painter, QRect(QPoint(0, 0), logicalSize), mode, state);
        return pm;
    }

    QIconEngine *clone() const override
    {
        return new DialogVectorIconEngine(m_kind);
    }

private:
    DialogIcon m_kind;
};

QIcon makeDialogIcon(DialogIcon kind)
{
    return QIcon(new DialogVectorIconEngine(kind));
}

class FluentCheckBox final : public QCheckBox
{
public:
    using QCheckBox::QCheckBox;

    QSize sizeHint() const override
    {
        constexpr int kBox = 16;
        if (text().isEmpty()) {
            return QSize(kBox + 2, kBox + 2);
        }
        const QFontMetrics fm(font());
        return QSize(kBox + 8 + fm.horizontalAdvance(text()) + 4, qMax(kBox + 4, fm.height() + 4));
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QPalette pal = qApp ? qApp->palette() : palette();
        constexpr qreal kBox = 16.0;
        const qreal y = (height() - kBox) / 2.0;
        const QRectF boxRect(1.0, y, kBox, kBox);

        const bool checked = isChecked();
        const bool hovered = underMouse() && isEnabled();

        if (checked) {
            const QColor fill = hovered ? QColor(0x10, 0x6E, 0xBE) : QColor(0x00, 0x78, 0xD4);
            p.setPen(QPen(fill, 1.0));
            p.setBrush(fill);
            p.drawRoundedRect(boxRect, 4.0, 4.0);

            QPainterPath mark;
            mark.moveTo(boxRect.left() + 3.8, boxRect.top() + 8.3);
            mark.lineTo(boxRect.left() + 6.8, boxRect.top() + 11.3);
            mark.lineTo(boxRect.left() + 12.4, boxRect.top() + 5.1);
            p.setPen(QPen(Qt::white, 1.85, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(mark);
        } else {
            const QColor border = hovered ? QColor(0x00, 0x78, 0xD4) : pal.color(QPalette::Dark);
            const QColor bg = hovered ? pal.color(QPalette::Midlight) : pal.color(QPalette::Base);
            p.setPen(QPen(border, 1.35));
            p.setBrush(bg);
            p.drawRoundedRect(boxRect.adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);
        }

        if (!text().isEmpty()) {
            const QRectF textRect(boxRect.right() + 7.0, 0.0, width() - boxRect.right() - 7.0, height());
            p.setFont(font());
            p.setPen(isEnabled()
                         ? pal.color(QPalette::WindowText)
                         : pal.color(QPalette::Disabled, QPalette::WindowText));
            p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text());
        }
    }
};

QFrame *makeCardFrame(QWidget *parent)
{
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("sshSectionCard"));
    card->setFrameShape(QFrame::NoFrame);
    return card;
}

QLabel *makeSectionHeading(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("sshSectionHeading"));
    return label;
}

QLabel *makeFieldLabel(const QString &text, bool required, QWidget *parent)
{
    const QString html = required
        ? QStringLiteral("%1 <span style=\"color:#0078D4;\">*</span>").arg(text.toHtmlEscaped())
        : text.toHtmlEscaped();
    auto *label = new QLabel(html, parent);
    label->setObjectName(QStringLiteral("sshFieldLabel"));
    return label;
}

QWidget *makeOptionalFieldLabel(const QString &text, const QString &suffix, QWidget *parent)
{
    auto *container = new QWidget(parent);
    auto *row = new QHBoxLayout(container);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);

    auto *mainLabel = new QLabel(text, container);
    mainLabel->setObjectName(QStringLiteral("sshFieldLabel"));
    auto *suffixLabel = new QLabel(suffix, container);
    suffixLabel->setObjectName(QStringLiteral("sshFieldOptionalSuffix"));
    row->addWidget(mainLabel);
    row->addWidget(suffixLabel);
    row->addStretch(1);
    return container;
}

QToolButton *makeQuickPathChip(const QString &pathText, QLineEdit *targetEdit, QWidget *parent)
{
    auto *chip = new QToolButton(parent);
    chip->setObjectName(QStringLiteral("sshQuickChip"));
    chip->setText(pathText);
    chip->setCursor(Qt::PointingHandCursor);
    chip->setFocusPolicy(Qt::NoFocus);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(9);
    chip->setFont(mono);
    QObject::connect(chip, &QToolButton::clicked, targetEdit, [targetEdit, pathText]() {
        if (targetEdit) {
            targetEdit->setText(pathText);
        }
    });
    return chip;
}

QFont monospaceInputFont(const QWidget *refWidget)
{
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const int basePt = refWidget ? refWidget->font().pointSize() : 9;
    if (basePt > 0) {
        mono.setPointSize(basePt);
    }
    return mono;
}

} // namespace

SshServerDialog::SshServerDialog(SshService *sshService,
                                 QWidget *parent,
                                 TabIndex initialTab)
    : QDialog(parent)
    , m_sshService(sshService)
    , m_mode(Mode::Add)
{
    setupUi(initialTab);
    onAuthTypeChanged();
    loadSshConfigFile(SshConfigParser::defaultConfigPath());
    setTestStatus(TestState::Idle, tr("未测试"));
    updateActionState();
}

SshServerDialog::SshServerDialog(SshService *sshService,
                                 const SshServerConfig &existingServer,
                                 QWidget *parent)
    : QDialog(parent)
    , m_sshService(sshService)
    , m_mode(Mode::Edit)
    , m_editingServer(existingServer)
{
    setupUi(ManualTab);
    populateManualFields(existingServer);
    onAuthTypeChanged();
    setTestStatus(TestState::Idle, tr("未测试"));
    updateActionState();
}

SshServerDialog::~SshServerDialog()
{
    cancelOngoingTest();
}

void SshServerDialog::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange ||
                  event->type() == QEvent::ApplicationPaletteChange)) {
        refreshThemeDependentIconsAndBadges();
    }
}

void SshServerDialog::setupUi(TabIndex initialTab)
{
    setObjectName(QStringLiteral("sshServerDialog"));
    setWindowTitle(m_mode == Mode::Edit
                       ? tr("编辑 SSH 服务器")
                       : tr("添加 SSH 服务器"));
    setModal(true);
    setMinimumSize(620, 520);
    resize(660, 558);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(createHeaderBar(initialTab));

    m_pageStack = new QStackedWidget(this);
    m_pageStack->setObjectName(QStringLiteral("sshServerPageStack"));
    m_pageStack->addWidget(createManualPage());
    if (m_mode == Mode::Add) {
        m_pageStack->addWidget(createImportPage());
        m_pageStack->setCurrentIndex(static_cast<int>(initialTab));
    }
    root->addWidget(m_pageStack, 1);

    root->addWidget(createFooterBar());

    applyDialogStyle();
    refreshThemeDependentIconsAndBadges();
}

QWidget *SshServerDialog::createHeaderBar(TabIndex initialTab)
{
    auto *header = new QFrame(this);
    header->setObjectName(QStringLiteral("sshDialogHeader"));
    header->setFrameShape(QFrame::NoFrame);

    auto *row = new QHBoxLayout(header);
    row->setContentsMargins(20, 14, 20, 14);
    row->setSpacing(12);

    m_headerIconLabel = new QLabel(header);
    m_headerIconLabel->setObjectName(QStringLiteral("sshHeaderIconBadge"));
    m_headerIconLabel->setFixedSize(38, 38);
    m_headerIconLabel->setAlignment(Qt::AlignCenter);
    row->addWidget(m_headerIconLabel);

    auto *titleCol = new QVBoxLayout();
    titleCol->setContentsMargins(0, 0, 0, 0);
    titleCol->setSpacing(2);

    auto *titleLabel = new QLabel(
        m_mode == Mode::Edit ? tr("编辑 SSH 服务器") : tr("添加 SSH 服务器"), header);
    titleLabel->setObjectName(QStringLiteral("sshHeaderTitle"));
    titleCol->addWidget(titleLabel);

    auto *subtitleLabel = new QLabel(
        m_mode == Mode::Edit
            ? tr("修改连接参数、认证方式或默认远程浏览目录")
            : tr("连接远程主机浏览目录，并直接将远程图片加入对比"),
        header);
    subtitleLabel->setObjectName(QStringLiteral("sshHeaderSubtitle"));
    titleCol->addWidget(subtitleLabel);

    row->addLayout(titleCol, 1);

    if (m_mode == Mode::Add) {
        auto *switcher = new QFrame(header);
        switcher->setObjectName(QStringLiteral("sshModeSwitcher"));
        switcher->setFrameShape(QFrame::NoFrame);

        auto *segLayout = new QHBoxLayout(switcher);
        segLayout->setContentsMargins(3, 3, 3, 3);
        segLayout->setSpacing(2);

        m_tabButtonGroup = new QButtonGroup(this);
        m_tabButtonGroup->setExclusive(true);

        m_manualTabButton = new QToolButton(switcher);
        m_manualTabButton->setObjectName(QStringLiteral("sshSegmentManualButton"));
        m_manualTabButton->setText(tr("手动输入"));
        m_manualTabButton->setIcon(FluentStyle::icon(FluentStyle::Icon::Edit));
        m_manualTabButton->setIconSize(QSize(13, 13));
        m_manualTabButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_manualTabButton->setCheckable(true);
        m_manualTabButton->setCursor(Qt::PointingHandCursor);

        m_importTabButton = new QToolButton(switcher);
        m_importTabButton->setObjectName(QStringLiteral("sshSegmentImportButton"));
        m_importTabButton->setText(tr("从 SSH Config 导入"));
        m_importTabButton->setIcon(makeDialogIcon(DialogIcon::Document));
        m_importTabButton->setIconSize(QSize(13, 13));
        m_importTabButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_importTabButton->setCheckable(true);
        m_importTabButton->setCursor(Qt::PointingHandCursor);

        m_tabButtonGroup->addButton(m_manualTabButton, static_cast<int>(ManualTab));
        m_tabButtonGroup->addButton(m_importTabButton, static_cast<int>(ImportTab));

        segLayout->addWidget(m_manualTabButton);
        segLayout->addWidget(m_importTabButton);

        if (initialTab == ImportTab) {
            m_importTabButton->setChecked(true);
        } else {
            m_manualTabButton->setChecked(true);
        }

        connect(m_tabButtonGroup, &QButtonGroup::idClicked, this, [this](int id) {
            setCurrentTab(static_cast<TabIndex>(id));
        });

        row->addWidget(switcher, 0, Qt::AlignVCenter);
    }

    return header;
}

QWidget *SshServerDialog::createManualPage()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("sshManualPage"));

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);

    // ---- Card 1: Connection Information ----
    QFrame *connCard = makeCardFrame(page);
    auto *connLayout = new QVBoxLayout(connCard);
    connLayout->setContentsMargins(14, 12, 14, 14);
    connLayout->setSpacing(10);

    auto *connHeader = new QHBoxLayout();
    connHeader->setContentsMargins(0, 0, 0, 0);
    connHeader->setSpacing(8);
    connHeader->addWidget(makeSectionHeading(tr("连接信息"), connCard));
    connHeader->addStretch();

    m_configHostBadge = new QFrame(connCard);
    m_configHostBadge->setObjectName(QStringLiteral("sshConfigHostBadge"));
    auto *badgeLayout = new QHBoxLayout(m_configHostBadge);
    badgeLayout->setContentsMargins(8, 2, 6, 2);
    badgeLayout->setSpacing(4);
    m_configHostBadgeLabel = new QLabel(m_configHostBadge);
    m_configHostBadgeLabel->setObjectName(QStringLiteral("sshConfigHostBadgeLabel"));
    auto *unlinkBtn = new QToolButton(m_configHostBadge);
    unlinkBtn->setObjectName(QStringLiteral("sshConfigHostUnlinkButton"));
    unlinkBtn->setText(QStringLiteral("×"));
    unlinkBtn->setToolTip(tr("解除关联的 SSH Config Host"));
    unlinkBtn->setCursor(Qt::PointingHandCursor);
    unlinkBtn->setFocusPolicy(Qt::NoFocus);
    badgeLayout->addWidget(m_configHostBadgeLabel);
    badgeLayout->addWidget(unlinkBtn);
    m_configHostBadge->setVisible(false);
    connect(unlinkBtn, &QToolButton::clicked, this, [this]() {
        setConfigHostAssociation(QString(), QString());
        updateActionState();
    });
    connHeader->addWidget(m_configHostBadge);
    connLayout->addLayout(connHeader);

    // Row 1: Host (9) + Port (3)
    auto *hostPortRow = new QHBoxLayout();
    hostPortRow->setSpacing(10);

    auto *hostCol = new QVBoxLayout();
    hostCol->setSpacing(4);
    hostCol->addWidget(makeFieldLabel(tr("主机地址"), true, connCard));
    m_hostEdit = new QLineEdit(connCard);
    m_hostEdit->setObjectName(QStringLiteral("sshHostEdit"));
    m_hostEdit->setFont(monospaceInputFont(m_hostEdit));
    m_hostEdit->setPlaceholderText(tr("IP 地址或域名，例如 192.168.1.100"));
    hostCol->addWidget(m_hostEdit);

    auto *portCol = new QVBoxLayout();
    portCol->setSpacing(4);
    portCol->addWidget(makeFieldLabel(tr("端口"), false, connCard));
    m_portSpin = new QSpinBox(connCard);
    m_portSpin->setObjectName(QStringLiteral("sshPortSpin"));
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(22);
    m_portSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_portSpin->setFont(monospaceInputFont(m_portSpin));
    portCol->addWidget(m_portSpin);

    hostPortRow->addLayout(hostCol, 9);
    hostPortRow->addLayout(portCol, 3);
    connLayout->addLayout(hostPortRow);
    connLayout->addSpacing(2);

    // Row 2: Username (1) + Display Name (1)
    auto *userNameRow = new QHBoxLayout();
    userNameRow->setSpacing(10);

    auto *userCol = new QVBoxLayout();
    userCol->setSpacing(4);
    userCol->addWidget(makeFieldLabel(tr("用户名"), false, connCard));
    m_usernameEdit = new QLineEdit(connCard);
    m_usernameEdit->setObjectName(QStringLiteral("sshUserEdit"));
    m_usernameEdit->setPlaceholderText(tr("登录用户名，例如 ubuntu"));
    userCol->addWidget(m_usernameEdit);

    auto *nameCol = new QVBoxLayout();
    nameCol->setSpacing(4);
    nameCol->addWidget(makeOptionalFieldLabel(tr("显示名称"), tr("（可选）"), connCard));
    m_nameEdit = new QLineEdit(connCard);
    m_nameEdit->setObjectName(QStringLiteral("sshNameEdit"));
    m_nameEdit->setPlaceholderText(tr("留空自动使用主机名"));
    nameCol->addWidget(m_nameEdit);

    userNameRow->addLayout(userCol, 1);
    userNameRow->addLayout(nameCol, 1);
    connLayout->addLayout(userNameRow);

    layout->addWidget(connCard);

    // ---- Card 2: Authentication ----
    QFrame *authCard = makeCardFrame(page);
    auto *authLayout = new QVBoxLayout(authCard);
    authLayout->setContentsMargins(14, 12, 14, 14);
    authLayout->setSpacing(10);

    authLayout->addWidget(makeSectionHeading(tr("身份认证"), authCard));

    auto *authPillRow = new QHBoxLayout();
    authPillRow->setSpacing(8);
    m_authButtonGroup = new QButtonGroup(this);
    m_authButtonGroup->setExclusive(true);

    auto makeAuthButton = [authCard](const QString &objName, const QString &text, DialogIcon iconKind) {
        auto *btn = new QToolButton(authCard);
        btn->setObjectName(objName);
        btn->setProperty("sshAuthPill", true);
        btn->setText(text);
        btn->setIcon(makeDialogIcon(iconKind));
        btn->setIconSize(QSize(14, 14));
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setMinimumHeight(34);
        return btn;
    };

    m_authAutoButton = makeAuthButton(
        QStringLiteral("sshAuthAutoButton"), tr("自动认证"), DialogIcon::ShieldCheck);
    m_authKeyButton = makeAuthButton(
        QStringLiteral("sshAuthKeyButton"), tr("私钥文件"), DialogIcon::Key);
    m_authPasswordButton = makeAuthButton(
        QStringLiteral("sshAuthPasswordButton"), tr("密码登录"), DialogIcon::Lock);

    m_authButtonGroup->addButton(m_authAutoButton, static_cast<int>(SshServerConfig::AuthType::Auto));
    m_authButtonGroup->addButton(m_authKeyButton, static_cast<int>(SshServerConfig::AuthType::KeyFile));
    m_authButtonGroup->addButton(m_authPasswordButton, static_cast<int>(SshServerConfig::AuthType::Password));
    m_authAutoButton->setChecked(true);

    authPillRow->addWidget(m_authAutoButton, 1);
    authPillRow->addWidget(m_authKeyButton, 1);
    authPillRow->addWidget(m_authPasswordButton, 1);
    authLayout->addLayout(authPillRow);

    // Compact detail stack (matched heights prevent dialog jumping when switching auth mode)
    m_authDetailStack = new QStackedWidget(authCard);
    m_authDetailStack->setObjectName(QStringLiteral("sshAuthDetailStack"));

    // Page 0: Auto info banner
    auto *autoPage = new QWidget(m_authDetailStack);
    auto *autoLayout = new QVBoxLayout(autoPage);
    autoLayout->setContentsMargins(0, 2, 0, 0);
    auto *infoBanner = new QFrame(autoPage);
    infoBanner->setObjectName(QStringLiteral("sshAuthInfoBanner"));
    auto *infoRow = new QHBoxLayout(infoBanner);
    infoRow->setContentsMargins(10, 9, 10, 9);
    infoRow->setSpacing(8);
    m_autoInfoIconLabel = new QLabel(infoBanner);
    m_autoInfoIconLabel->setFixedSize(16, 16);
    auto *infoText = new QLabel(
        tr("自动沿用本机 ssh-agent、默认密钥（~/.ssh/id_*）及 ~/.ssh/config 规则，无需重复配置。"),
        infoBanner);
    infoText->setObjectName(QStringLiteral("sshMutedHintLabel"));
    infoText->setWordWrap(true);
    infoRow->addWidget(m_autoInfoIconLabel, 0, Qt::AlignVCenter);
    infoRow->addWidget(infoText, 1);
    autoLayout->addWidget(infoBanner);
    autoLayout->addStretch();
    m_authDetailStack->addWidget(autoPage);

    // Page 1: KeyFile (Key path + browse on left; optional passphrase + remember on right)
    auto *keyPage = new QWidget(m_authDetailStack);
    auto *keyRow = new QHBoxLayout(keyPage);
    keyRow->setContentsMargins(0, 2, 0, 0);
    keyRow->setSpacing(10);

    auto *keyPathCol = new QVBoxLayout();
    keyPathCol->setSpacing(4);
    keyPathCol->addWidget(makeFieldLabel(tr("私钥路径"), true, keyPage));
    auto *keyInputRow = new QHBoxLayout();
    keyInputRow->setSpacing(6);
    m_keyPathEdit = new QLineEdit(keyPage);
    m_keyPathEdit->setObjectName(QStringLiteral("sshKeyPathEdit"));
    m_keyPathEdit->setFont(monospaceInputFont(m_keyPathEdit));
    m_keyPathEdit->setPlaceholderText(tr("例如 ~/.ssh/id_ed25519"));
    m_keyBrowseButton = new QPushButton(tr("浏览…"), keyPage);
    m_keyBrowseButton->setObjectName(QStringLiteral("sshKeyBrowseButton"));
    m_keyBrowseButton->setCursor(Qt::PointingHandCursor);
    keyInputRow->addWidget(m_keyPathEdit, 1);
    keyInputRow->addWidget(m_keyBrowseButton);
    keyPathCol->addLayout(keyInputRow);

    auto *keyPassCol = new QVBoxLayout();
    keyPassCol->setSpacing(4);
    auto *keyPassHeader = new QHBoxLayout();
    keyPassHeader->setContentsMargins(0, 0, 0, 0);
    keyPassHeader->addWidget(makeOptionalFieldLabel(tr("私钥口令"), tr("（可选）"), keyPage));
    keyPassHeader->addStretch();
    m_rememberKeyCheck = new FluentCheckBox(tr("记住"), keyPage);
    m_rememberKeyCheck->setObjectName(QStringLiteral("sshRememberKeyCheck"));
    m_rememberKeyCheck->setCursor(Qt::PointingHandCursor);
    keyPassHeader->addWidget(m_rememberKeyCheck);
    keyPassCol->addLayout(keyPassHeader);

    m_keyPassphraseEdit = new QLineEdit(keyPage);
    m_keyPassphraseEdit->setObjectName(QStringLiteral("sshKeyPassphraseEdit"));
    m_keyPassphraseEdit->setEchoMode(QLineEdit::Password);
    m_keyPassphraseEdit->setPlaceholderText(tr("无密码私钥可留空"));
    m_keyPassToggleAction = m_keyPassphraseEdit->addAction(
        makeDialogIcon(DialogIcon::EyeOpen), QLineEdit::TrailingPosition);
    m_keyPassToggleAction->setToolTip(tr("显示/隐藏口令"));
    connect(m_keyPassToggleAction, &QAction::triggered, this, [this]() {
        const bool show = (m_keyPassphraseEdit->echoMode() == QLineEdit::Password);
        m_keyPassphraseEdit->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
        m_keyPassToggleAction->setIcon(makeDialogIcon(show ? DialogIcon::EyeClosed : DialogIcon::EyeOpen));
    });
    keyPassCol->addWidget(m_keyPassphraseEdit);

    keyRow->addLayout(keyPathCol, 7);
    keyRow->addLayout(keyPassCol, 5);
    m_authDetailStack->addWidget(keyPage);

    // Page 2: Password
    auto *pwPage = new QWidget(m_authDetailStack);
    auto *pwCol = new QVBoxLayout(pwPage);
    pwCol->setContentsMargins(0, 2, 0, 0);
    pwCol->setSpacing(6);

    auto *pwInputRow = new QHBoxLayout();
    pwInputRow->setSpacing(10);
    m_passwordEdit = new QLineEdit(pwPage);
    m_passwordEdit->setObjectName(QStringLiteral("sshPasswordEdit"));
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText(tr("输入 SSH 登录密码（留空则在连接时弹窗询问）"));
    m_passwordToggleAction = m_passwordEdit->addAction(
        makeDialogIcon(DialogIcon::EyeOpen), QLineEdit::TrailingPosition);
    m_passwordToggleAction->setToolTip(tr("显示/隐藏密码"));
    connect(m_passwordToggleAction, &QAction::triggered, this, [this]() {
        const bool show = (m_passwordEdit->echoMode() == QLineEdit::Password);
        m_passwordEdit->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
        m_passwordToggleAction->setIcon(makeDialogIcon(show ? DialogIcon::EyeClosed : DialogIcon::EyeOpen));
    });
    m_rememberPasswordCheck = new FluentCheckBox(tr("记住密码"), pwPage);
    m_rememberPasswordCheck->setObjectName(QStringLiteral("sshRememberPasswordCheck"));
    m_rememberPasswordCheck->setCursor(Qt::PointingHandCursor);
    pwInputRow->addWidget(m_passwordEdit, 1);
    pwInputRow->addWidget(m_rememberPasswordCheck);
    pwCol->addLayout(pwInputRow);

    m_passwordHintLabel = new QLabel(
        tr("未勾选时仅在本次运行期间保留于内存；勾选后会以明文保存于本机配置。"), pwPage);
    m_passwordHintLabel->setObjectName(QStringLiteral("sshPasswordHintLabel"));
    m_passwordHintLabel->setWordWrap(true);
    pwCol->addWidget(m_passwordHintLabel);
    m_authDetailStack->addWidget(pwPage);

    authLayout->addWidget(m_authDetailStack);
    layout->addWidget(authCard);

    // ---- Card 3: Directory & ProxyJump ----
    QFrame *dirCard = makeCardFrame(page);
    auto *dirGrid = new QGridLayout(dirCard);
    dirGrid->setContentsMargins(14, 12, 14, 14);
    dirGrid->setHorizontalSpacing(12);
    dirGrid->setVerticalSpacing(5);
    dirGrid->setColumnStretch(0, 1);
    dirGrid->setColumnStretch(1, 1);

    auto *initHeader = new QHBoxLayout();
    initHeader->setContentsMargins(0, 0, 0, 0);
    initHeader->setSpacing(4);
    initHeader->addWidget(makeFieldLabel(tr("初始浏览目录"), false, dirCard));
    initHeader->addStretch();

    m_initialPathEdit = new QLineEdit(QStringLiteral("~"), dirCard);
    m_initialPathEdit->setObjectName(QStringLiteral("sshInitialPathEdit"));
    m_initialPathEdit->setFont(monospaceInputFont(m_initialPathEdit));
    m_initialPathEdit->setPlaceholderText(tr("~、/ 或 /data/images"));

    initHeader->addWidget(makeQuickPathChip(QStringLiteral("~"), m_initialPathEdit, dirCard));
    initHeader->addWidget(makeQuickPathChip(QStringLiteral("/"), m_initialPathEdit, dirCard));
    initHeader->addWidget(makeQuickPathChip(QStringLiteral("/data"), m_initialPathEdit, dirCard));

    m_proxyJumpEdit = new QLineEdit(dirCard);
    m_proxyJumpEdit->setObjectName(QStringLiteral("sshProxyJumpEdit"));
    m_proxyJumpEdit->setFont(monospaceInputFont(m_proxyJumpEdit));
    m_proxyJumpEdit->setPlaceholderText(tr("例如 bastion 或 user@jump:22"));

    dirGrid->addLayout(initHeader, 0, 0, Qt::AlignVCenter);
    dirGrid->addWidget(makeOptionalFieldLabel(tr("跳板机 ProxyJump"), tr("（可选）"), dirCard),
                       0, 1, Qt::AlignVCenter);
    dirGrid->addWidget(m_initialPathEdit, 1, 0);
    dirGrid->addWidget(m_proxyJumpEdit, 1, 1);
    layout->addWidget(dirCard);

    layout->addStretch(1);

    connect(m_authButtonGroup, &QButtonGroup::idClicked,
            this, &SshServerDialog::onAuthTypeChanged);
    connect(m_keyBrowseButton, &QPushButton::clicked,
            this, &SshServerDialog::onBrowseKeyFile);

    connect(m_nameEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_hostEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_usernameEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_keyPathEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_proxyJumpEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_portSpin, &QSpinBox::valueChanged, this, &SshServerDialog::updateActionState);

    return page;
}

QWidget *SshServerDialog::createImportPage()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("sshImportPage"));

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);

    // ---- Card 1: Config File Source ----
    QFrame *sourceCard = makeCardFrame(page);
    auto *sourceRow = new QHBoxLayout(sourceCard);
    sourceRow->setContentsMargins(14, 10, 14, 10);
    sourceRow->setSpacing(8);

    auto *pathLabel = new QLabel(tr("配置文件"), sourceCard);
    pathLabel->setObjectName(QStringLiteral("sshSectionHeading"));
    m_configPathEdit = new QLineEdit(sourceCard);
    m_configPathEdit->setObjectName(QStringLiteral("sshConfigPathEdit"));
    m_configPathEdit->setFont(monospaceInputFont(m_configPathEdit));
    m_configPathEdit->setPlaceholderText(SshConfigParser::defaultConfigPath());

    m_configBrowseButton = new QPushButton(tr("浏览…"), sourceCard);
    m_configBrowseButton->setObjectName(QStringLiteral("sshConfigBrowseButton"));
    m_configBrowseButton->setCursor(Qt::PointingHandCursor);

    m_configReloadButton = new QPushButton(
        FluentStyle::icon(FluentStyle::Icon::Refresh), tr("重载"), sourceCard);
    m_configReloadButton->setObjectName(QStringLiteral("sshConfigReloadButton"));
    m_configReloadButton->setIconSize(QSize(13, 13));
    m_configReloadButton->setCursor(Qt::PointingHandCursor);

    sourceRow->addWidget(pathLabel);
    sourceRow->addWidget(m_configPathEdit, 1);
    sourceRow->addWidget(m_configBrowseButton);
    sourceRow->addWidget(m_configReloadButton);
    layout->addWidget(sourceCard);

    // ---- Card 2: Host Picker ----
    QFrame *listCard = makeCardFrame(page);
    auto *listCardLayout = new QVBoxLayout(listCard);
    listCardLayout->setContentsMargins(0, 0, 0, 0);
    listCardLayout->setSpacing(0);

    auto *toolbar = new QFrame(listCard);
    toolbar->setObjectName(QStringLiteral("sshImportToolbar"));
    auto *toolbarRow = new QHBoxLayout(toolbar);
    toolbarRow->setContentsMargins(12, 8, 12, 8);
    toolbarRow->setSpacing(8);

    m_configFilterEdit = new QLineEdit(toolbar);
    m_configFilterEdit->setObjectName(QStringLiteral("sshConfigFilterEdit"));
    m_configFilterEdit->setClearButtonEnabled(true);
    m_configFilterEdit->setPlaceholderText(tr("按别名、主机地址或用户名筛选…"));

    m_configStatusLabel = new QLabel(toolbar);
    m_configStatusLabel->setObjectName(QStringLiteral("sshConfigStatusLabel"));

    m_selectAllButton = new QToolButton(toolbar);
    m_selectAllButton->setObjectName(QStringLiteral("sshConfigSelectAllButton"));
    m_selectAllButton->setProperty("sshSubtleAction", true);
    m_selectAllButton->setText(tr("全选"));
    m_selectAllButton->setCursor(Qt::PointingHandCursor);

    m_clearSelectionButton = new QToolButton(toolbar);
    m_clearSelectionButton->setObjectName(QStringLiteral("sshConfigClearSelectionButton"));
    m_clearSelectionButton->setProperty("sshSubtleAction", true);
    m_clearSelectionButton->setText(tr("清空"));
    m_clearSelectionButton->setCursor(Qt::PointingHandCursor);

    toolbarRow->addWidget(m_configFilterEdit, 1);
    toolbarRow->addWidget(m_configStatusLabel);
    toolbarRow->addWidget(m_selectAllButton);
    toolbarRow->addWidget(m_clearSelectionButton);
    listCardLayout->addWidget(toolbar);

    m_importListStack = new QStackedWidget(listCard);
    m_importListStack->setObjectName(QStringLiteral("sshImportListStack"));

    m_configList = new QListWidget(m_importListStack);
    m_configList->setObjectName(QStringLiteral("sshConfigHostList"));
    m_configList->setFrameShape(QFrame::NoFrame);
    m_configList->setSelectionMode(QAbstractItemView::NoSelection);
    m_configList->setFocusPolicy(Qt::NoFocus);
    m_configList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_configList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);

    m_configEmptyLabel = new QLabel(m_importListStack);
    m_configEmptyLabel->setObjectName(QStringLiteral("sshConfigEmptyLabel"));
    m_configEmptyLabel->setAlignment(Qt::AlignCenter);
    m_configEmptyLabel->setWordWrap(true);
    m_configEmptyLabel->setContentsMargins(24, 24, 24, 24);

    m_importListStack->addWidget(m_configList);
    m_importListStack->addWidget(m_configEmptyLabel);
    listCardLayout->addWidget(m_importListStack, 1);

    layout->addWidget(listCard, 1);

    // ---- Card 3: Default Initial Directory ----
    QFrame *initCard = makeCardFrame(page);
    auto *initRow = new QHBoxLayout(initCard);
    initRow->setContentsMargins(14, 10, 14, 10);
    initRow->setSpacing(8);

    auto *initLabel = new QLabel(tr("默认初始目录"), initCard);
    initLabel->setObjectName(QStringLiteral("sshSectionHeading"));
    m_importInitialPathEdit = new QLineEdit(QStringLiteral("~"), initCard);
    m_importInitialPathEdit->setObjectName(QStringLiteral("sshImportInitialPathEdit"));
    m_importInitialPathEdit->setFont(monospaceInputFont(m_importInitialPathEdit));
    m_importInitialPathEdit->setPlaceholderText(tr("~、/ 或 /data/images"));

    initRow->addWidget(initLabel);
    initRow->addWidget(m_importInitialPathEdit, 1);
    initRow->addWidget(makeQuickPathChip(QStringLiteral("~"), m_importInitialPathEdit, initCard));
    initRow->addWidget(makeQuickPathChip(QStringLiteral("/"), m_importInitialPathEdit, initCard));
    initRow->addWidget(makeQuickPathChip(QStringLiteral("/data"), m_importInitialPathEdit, initCard));
    layout->addWidget(initCard);

    connect(m_configBrowseButton, &QPushButton::clicked,
            this, &SshServerDialog::onBrowseConfigFile);
    connect(m_configReloadButton, &QPushButton::clicked,
            this, &SshServerDialog::onReloadConfigFile);
    connect(m_configPathEdit, &QLineEdit::returnPressed,
            this, &SshServerDialog::onReloadConfigFile);
    connect(m_configFilterEdit, &QLineEdit::textChanged,
            this, &SshServerDialog::onFilterTextChanged);
    connect(m_selectAllButton, &QToolButton::clicked,
            this, &SshServerDialog::onSelectAllConfigHosts);
    connect(m_clearSelectionButton, &QToolButton::clicked,
            this, &SshServerDialog::onClearConfigSelection);
    connect(m_configList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item) {
            return;
        }
        for (const HostRowBinding &binding : std::as_const(m_hostRows)) {
            if (binding.item == item && binding.checkBox) {
                binding.checkBox->toggle();
                break;
            }
        }
    });

    return page;
}

QWidget *SshServerDialog::createFooterBar()
{
    auto *footer = new QFrame(this);
    footer->setObjectName(QStringLiteral("sshDialogFooter"));
    footer->setFrameShape(QFrame::NoFrame);

    auto *row = new QHBoxLayout(footer);
    row->setContentsMargins(20, 12, 20, 12);
    row->setSpacing(10);

    m_footerManualLeft = new QWidget(footer);
    auto *testRow = new QHBoxLayout(m_footerManualLeft);
    testRow->setContentsMargins(0, 0, 0, 0);
    testRow->setSpacing(8);

    m_testButton = new QPushButton(makeDialogIcon(DialogIcon::Pulse), tr("测试连接"), m_footerManualLeft);
    m_testButton->setObjectName(QStringLiteral("sshTestButton"));
    m_testButton->setIconSize(QSize(13, 13));
    m_testButton->setCursor(Qt::PointingHandCursor);

    m_testStatusLabel = new QLabel(m_footerManualLeft);
    m_testStatusLabel->setObjectName(QStringLiteral("sshTestStatusLabel"));
    m_testStatusLabel->setMaximumWidth(285);

    testRow->addWidget(m_testButton);
    testRow->addWidget(m_testStatusLabel);
    row->addWidget(m_footerManualLeft);

    m_footerImportHint = new QLabel(
        tr("导入后自动保留 SSH Config 中的密钥、跳板机与代理配置"), footer);
    m_footerImportHint->setObjectName(QStringLiteral("sshMutedHintLabel"));
    m_footerImportHint->setVisible(false);
    row->addWidget(m_footerImportHint);

    row->addStretch(1);

    m_cancelButton = new QPushButton(tr("取消"), footer);
    m_cancelButton->setObjectName(QStringLiteral("sshDialogCancelButton"));
    m_cancelButton->setCursor(Qt::PointingHandCursor);

    m_confirmButton = new QPushButton(
        m_mode == Mode::Edit ? tr("保存修改") : tr("添加服务器"), footer);
    m_confirmButton->setObjectName(QStringLiteral("sshDialogConfirmButton"));
    m_confirmButton->setDefault(true);
    m_confirmButton->setCursor(Qt::PointingHandCursor);

    row->addWidget(m_cancelButton);
    row->addWidget(m_confirmButton);

    connect(m_testButton, &QPushButton::clicked,
            this, &SshServerDialog::onTestConnection);
    connect(m_confirmButton, &QPushButton::clicked,
            this, &SshServerDialog::onConfirmClicked);
    connect(m_cancelButton, &QPushButton::clicked,
            this, &QDialog::reject);

    return footer;
}

void SshServerDialog::applyDialogStyle()
{
    setStyleSheet(QStringLiteral(R"(
QDialog#sshServerDialog {
    background-color: palette(window);
    color: palette(window-text);
}
QFrame#sshDialogHeader {
    background-color: palette(base);
    border: none;
    border-bottom: 1px solid palette(mid);
}
QLabel#sshHeaderIconBadge {
    background-color: palette(midlight);
    border-radius: 8px;
}
QLabel#sshHeaderTitle {
    color: palette(window-text);
    font-size: 15px;
    font-weight: 700;
}
QLabel#sshHeaderSubtitle {
    color: palette(button-text);
    font-size: 12px;
}
QFrame#sshModeSwitcher {
    background-color: palette(alternate-base);
    border: 1px solid palette(mid);
    border-radius: 7px;
}
QFrame#sshModeSwitcher QToolButton {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 5px;
    padding: 5px 12px;
    color: palette(button-text);
    font-size: 12px;
    font-weight: 500;
}
QFrame#sshModeSwitcher QToolButton:hover {
    background-color: palette(light);
    color: palette(window-text);
}
QFrame#sshModeSwitcher QToolButton:checked {
    background-color: palette(base);
    border: 1px solid palette(mid);
    color: palette(link);
    font-weight: 600;
}
QFrame#sshSectionCard {
    background-color: palette(base);
    border: 1px solid palette(mid);
    border-radius: 8px;
}
QLabel#sshSectionHeading {
    color: palette(button-text);
    font-size: 12px;
    font-weight: 600;
}
QLabel#sshFieldLabel {
    color: palette(window-text);
    font-size: 12px;
    font-weight: 500;
}
QLabel#sshFieldOptionalSuffix {
    color: palette(button-text);
    font-size: 12px;
    font-weight: 400;
}
QLabel#sshMutedHintLabel, QLabel#sshPasswordHintLabel, QLabel#sshConfigEmptyLabel {
    color: palette(button-text);
    font-size: 12px;
}
QFrame#sshConfigHostBadge {
    background-color: palette(midlight);
    border-radius: 5px;
}
QLabel#sshConfigHostBadgeLabel {
    color: palette(link);
    font-size: 11px;
    font-weight: 600;
}
QToolButton#sshConfigHostUnlinkButton {
    background: transparent;
    border: none;
    color: palette(link);
    font-size: 13px;
    font-weight: 700;
    padding: 0px 2px;
}
QToolButton#sshConfigHostUnlinkButton:hover {
    color: palette(window-text);
}
QDialog#sshServerDialog QLineEdit,
QDialog#sshServerDialog QSpinBox {
    background-color: palette(alternate-base);
    border: 1px solid palette(mid);
    border-radius: 6px;
    padding: 6px 10px;
    min-height: 20px;
    color: palette(window-text);
    font-size: 12px;
    selection-background-color: #0078D4;
    selection-color: #FFFFFF;
}
QDialog#sshServerDialog QLineEdit:hover,
QDialog#sshServerDialog QSpinBox:hover {
    border-color: palette(dark);
}
QDialog#sshServerDialog QLineEdit:focus,
QDialog#sshServerDialog QSpinBox:focus {
    background-color: palette(base);
    border-color: #0078D4;
}
QDialog#sshServerDialog QToolButton[sshAuthPill="true"] {
    background-color: palette(alternate-base);
    border: 1px solid palette(mid);
    border-radius: 6px;
    padding: 6px 10px;
    color: palette(window-text);
    font-size: 12px;
    font-weight: 500;
}
QDialog#sshServerDialog QToolButton[sshAuthPill="true"]:hover {
    background-color: palette(light);
    border-color: palette(dark);
}
QDialog#sshServerDialog QToolButton[sshAuthPill="true"]:checked {
    background-color: palette(midlight);
    border: 1px solid #0078D4;
    color: palette(link);
    font-weight: 600;
}
QFrame#sshAuthInfoBanner {
    background-color: palette(alternate-base);
    border: 1px solid palette(mid);
    border-radius: 6px;
}
QToolButton#sshQuickChip {
    background-color: palette(alternate-base);
    border: 1px solid palette(mid);
    border-radius: 4px;
    padding: 1px 6px;
    color: palette(button-text);
    font-size: 11px;
}
QToolButton#sshQuickChip:hover {
    background-color: palette(midlight);
    border-color: #0078D4;
    color: palette(link);
}
QDialog#sshServerDialog QCheckBox {
    spacing: 6px;
    color: palette(window-text);
    font-size: 12px;
}
QFrame#sshImportToolbar {
    background-color: palette(alternate-base);
    border: none;
    border-bottom: 1px solid palette(mid);
    border-top-left-radius: 8px;
    border-top-right-radius: 8px;
}
QLabel#sshConfigStatusLabel {
    background-color: palette(base);
    border: 1px solid palette(mid);
    border-radius: 5px;
    padding: 3px 8px;
    color: palette(button-text);
    font-size: 11px;
    font-weight: 500;
}
QToolButton[sshSubtleAction="true"] {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 5px;
    padding: 4px 8px;
    color: palette(button-text);
    font-size: 12px;
}
QToolButton[sshSubtleAction="true"]:hover {
    background-color: palette(light);
    color: palette(window-text);
}
QListWidget#sshConfigHostList {
    background-color: palette(base);
    border: none;
    outline: none;
    border-bottom-left-radius: 8px;
    border-bottom-right-radius: 8px;
}
QFrame#sshConfigHostRow {
    background-color: transparent;
    border: none;
    border-bottom: 1px solid palette(mid);
}
QFrame#sshConfigHostRow:hover {
    background-color: palette(light);
}
QFrame#sshConfigHostRow[checkedRow="true"] {
    background-color: palette(midlight);
}
QLabel#sshHostAliasLabel {
    color: palette(window-text);
    font-size: 13px;
    font-weight: 600;
}
QLabel#sshHostTargetLabel {
    color: palette(button-text);
    font-size: 11px;
}
QLabel#sshHostAddedBadge {
    background-color: palette(midlight);
    color: palette(link);
    border-radius: 4px;
    padding: 1px 6px;
    font-size: 11px;
    font-weight: 600;
}
QLabel#sshHostMetaPill {
    background-color: palette(alternate-base);
    border: 1px solid palette(mid);
    border-radius: 4px;
    padding: 2px 6px;
    color: palette(button-text);
    font-size: 11px;
}
QToolButton#sshHostFillManualButton {
    background-color: palette(base);
    border: 1px solid palette(mid);
    border-radius: 5px;
    padding: 4px 10px;
    color: palette(window-text);
    font-size: 11px;
    font-weight: 500;
}
QToolButton#sshHostFillManualButton:hover {
    background-color: palette(midlight);
    border-color: #0078D4;
    color: palette(link);
}
QFrame#sshDialogFooter {
    background-color: palette(base);
    border: none;
    border-top: 1px solid palette(mid);
}
QDialog#sshServerDialog QPushButton {
    background-color: palette(base);
    border: 1px solid palette(dark);
    border-radius: 6px;
    padding: 6px 14px;
    color: palette(window-text);
    font-size: 12px;
    font-weight: 500;
    min-height: 20px;
}
QDialog#sshServerDialog QPushButton:hover {
    background-color: palette(light);
}
QDialog#sshServerDialog QPushButton:pressed {
    background-color: palette(midlight);
}
QDialog#sshServerDialog QPushButton:disabled {
    background-color: palette(alternate-base);
    border-color: palette(mid);
    color: palette(button-text);
}
QPushButton#sshDialogConfirmButton {
    background-color: #0078D4;
    border: 1px solid #0078D4;
    color: #FFFFFF;
    font-weight: 600;
    padding: 6px 18px;
}
QPushButton#sshDialogConfirmButton:hover {
    background-color: #106EBE;
    border-color: #106EBE;
}
QPushButton#sshDialogConfirmButton:pressed {
    background-color: #005A9E;
    border-color: #005A9E;
}
QPushButton#sshDialogConfirmButton:disabled {
    background-color: palette(alternate-base);
    border: 1px solid palette(mid);
    color: palette(button-text);
}
)"));
}

void SshServerDialog::refreshThemeDependentIconsAndBadges()
{
    const QPalette pal = qApp ? qApp->palette() : palette();
    if (m_headerIconLabel) {
        const FluentStyle::Icon iconKind = (m_mode == Mode::Edit)
            ? FluentStyle::Icon::Server
            : FluentStyle::Icon::ServerAdd;
        const QColor linkColor = pal.color(QPalette::Link);
        m_headerIconLabel->setPixmap(
            FluentStyle::icon(iconKind, linkColor).pixmap(QSize(18, 18)));
    }
    if (m_autoInfoIconLabel) {
        m_autoInfoIconLabel->setPixmap(
            makeDialogIcon(DialogIcon::Info).pixmap(QSize(15, 15)));
    }
    setTestStatus(m_testState, m_testStatusText);
}

void SshServerDialog::setTestStatus(TestState state, const QString &text)
{
    m_testState = state;
    m_testStatusText = text;
    if (!m_testStatusLabel) {
        return;
    }

    const QPalette pal = qApp ? qApp->palette() : palette();
    const bool dark = pal.color(QPalette::Window).lightness() < 128;
    QString prefix;
    QString styleSheet;
    switch (state) {
    case TestState::Idle:
        prefix = QStringLiteral("● ");
        styleSheet = QStringLiteral(
            "QLabel#sshTestStatusLabel { background-color: palette(alternate-base); "
            "border: 1px solid palette(mid); border-radius: 6px; padding: 4px 10px; "
            "color: palette(button-text); font-size: 12px; }");
        break;
    case TestState::Testing:
        prefix = QStringLiteral("◌ ");
        styleSheet = QStringLiteral(
            "QLabel#sshTestStatusLabel { background-color: palette(midlight); "
            "border: 1px solid #0078D4; border-radius: 6px; padding: 4px 10px; "
            "color: palette(link); font-size: 12px; font-weight: 500; }");
        break;
    case TestState::Success:
        prefix = QStringLiteral("✓ ");
        styleSheet = dark
            ? QStringLiteral(
                  "QLabel#sshTestStatusLabel { background-color: rgba(16, 124, 16, 56); "
                  "border: 1px solid rgba(108, 203, 95, 96); border-radius: 6px; padding: 4px 10px; "
                  "color: #6CCB5F; font-size: 12px; font-weight: 500; }")
            : QStringLiteral(
                  "QLabel#sshTestStatusLabel { background-color: #ECF7EE; "
                  "border: 1px solid #B7E1C0; border-radius: 6px; padding: 4px 10px; "
                  "color: #107C10; font-size: 12px; font-weight: 500; }");
        break;
    case TestState::Error:
        prefix = QStringLiteral("✕ ");
        styleSheet = dark
            ? QStringLiteral(
                  "QLabel#sshTestStatusLabel { background-color: rgba(197, 15, 31, 60); "
                  "border: 1px solid rgba(255, 153, 164, 96); border-radius: 6px; padding: 4px 10px; "
                  "color: #FF99A4; font-size: 12px; font-weight: 500; }")
            : QStringLiteral(
                  "QLabel#sshTestStatusLabel { background-color: #FDECEC; "
                  "border: 1px solid #F5C2C7; border-radius: 6px; padding: 4px 10px; "
                  "color: #C50F1F; font-size: 12px; font-weight: 500; }");
        break;
    }

    const QString fullText = prefix + text;
    m_testStatusLabel->setStyleSheet(styleSheet);
    m_testStatusLabel->setText(fullText);
    m_testStatusLabel->setToolTip(text);
}

void SshServerDialog::setConfigHostAssociation(const QString &configHost,
                                               const QString &configFilePath)
{
    m_manualConfigHost = configHost.trimmed();
    m_manualConfigFilePath = configFilePath.trimmed();
    const bool hasConfigHost = !m_manualConfigHost.isEmpty();
    if (m_configHostBadgeLabel) {
        m_configHostBadgeLabel->setText(tr("关联 Config Host: %1").arg(m_manualConfigHost));
    }
    if (m_configHostBadge) {
        m_configHostBadge->setVisible(hasConfigHost);
    }
}

void SshServerDialog::setCurrentTab(TabIndex tab)
{
    if (m_mode != Mode::Add || !m_pageStack) {
        return;
    }
    const int index = (tab == ImportTab) ? static_cast<int>(ImportTab) : static_cast<int>(ManualTab);
    m_pageStack->setCurrentIndex(index);
    if (m_manualTabButton && m_importTabButton) {
        const QSignalBlocker blocker(m_tabButtonGroup);
        m_manualTabButton->setChecked(index == static_cast<int>(ManualTab));
        m_importTabButton->setChecked(index == static_cast<int>(ImportTab));
    }
    updateActionState();
}

SshServerDialog::TabIndex SshServerDialog::currentTab() const
{
    if (m_mode == Mode::Add && m_pageStack && m_pageStack->currentIndex() == static_cast<int>(ImportTab)) {
        return ImportTab;
    }
    return ManualTab;
}

SshServerConfig::AuthType SshServerDialog::selectedAuthType() const
{
    if (!m_authButtonGroup) {
        return SshServerConfig::AuthType::Auto;
    }
    const int id = m_authButtonGroup->checkedId();
    if (id == static_cast<int>(SshServerConfig::AuthType::KeyFile)) {
        return SshServerConfig::AuthType::KeyFile;
    }
    if (id == static_cast<int>(SshServerConfig::AuthType::Password)) {
        return SshServerConfig::AuthType::Password;
    }
    return SshServerConfig::AuthType::Auto;
}

void SshServerDialog::setSelectedAuthType(SshServerConfig::AuthType authType)
{
    if (!m_authButtonGroup) {
        return;
    }
    if (QAbstractButton *btn = m_authButtonGroup->button(static_cast<int>(authType))) {
        btn->setChecked(true);
    } else if (m_authAutoButton) {
        m_authAutoButton->setChecked(true);
    }
}

void SshServerDialog::populateManualFields(const SshServerConfig &config)
{
    m_nameEdit->setText(config.name);
    m_hostEdit->setText(config.host);
    m_portSpin->setValue(qBound(1, config.port, 65535));
    m_usernameEdit->setText(config.username);
    setSelectedAuthType(config.authType);

    m_keyPathEdit->setText(config.identityFile);
    if (config.authType == SshServerConfig::AuthType::KeyFile) {
        m_keyPassphraseEdit->setText(config.password);
        m_rememberKeyCheck->setChecked(config.rememberPassword);
        m_passwordEdit->clear();
        m_rememberPasswordCheck->setChecked(false);
    } else if (config.authType == SshServerConfig::AuthType::Password) {
        m_passwordEdit->setText(config.password);
        m_rememberPasswordCheck->setChecked(config.rememberPassword);
        m_keyPassphraseEdit->clear();
        m_rememberKeyCheck->setChecked(false);
    } else {
        m_keyPassphraseEdit->clear();
        m_rememberKeyCheck->setChecked(false);
        m_passwordEdit->clear();
        m_rememberPasswordCheck->setChecked(false);
    }

    m_proxyJumpEdit->setText(config.proxyJump);
    m_initialPathEdit->setText(config.normalizedInitialPath());
    setConfigHostAssociation(config.configHost, config.configFilePath);
}

SshServerConfig SshServerDialog::buildManualConfig() const
{
    SshServerConfig config;
    if (m_mode == Mode::Edit) {
        config.id = m_editingServer.id;
    } else {
        config.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    config.name = m_nameEdit->text().trimmed();
    config.host = m_hostEdit->text().trimmed();
    config.port = m_portSpin->value();
    config.username = m_usernameEdit->text().trimmed();
    config.authType = selectedAuthType();
    config.identityFile = m_keyPathEdit->text().trimmed();
    if (config.authType == SshServerConfig::AuthType::KeyFile) {
        config.password = m_keyPassphraseEdit->text();
        config.rememberPassword = m_rememberKeyCheck->isChecked();
    } else if (config.authType == SshServerConfig::AuthType::Password) {
        config.password = m_passwordEdit->text();
        config.rememberPassword = m_rememberPasswordCheck->isChecked();
    } else {
        config.password.clear();
        config.rememberPassword = false;
    }

    config.proxyJump = m_proxyJumpEdit->text().trimmed();
    const QString initial = m_initialPathEdit->text().trimmed();
    config.initialPath = initial.isEmpty()
        ? QStringLiteral("~")
        : SshPath::normalizeRemotePath(initial);
    config.configHost = m_manualConfigHost;
    config.configFilePath = m_manualConfigFilePath;

    if (config.name.isEmpty()) {
        config.name = config.effectiveDisplayName();
    }
    return config;
}

QList<SshServerConfig> SshServerDialog::buildImportedConfigs() const
{
    QList<SshServerConfig> result;
    const QString configPath = m_configPathEdit ? m_configPathEdit->text().trimmed() : QString();
    const QString initialPath = (m_importInitialPathEdit && !m_importInitialPathEdit->text().trimmed().isEmpty())
        ? m_importInitialPathEdit->text().trimmed()
        : QStringLiteral("~");

    for (const HostRowBinding &binding : m_hostRows) {
        if (!binding.checkBox || !binding.checkBox->isChecked()) {
            continue;
        }
        if (binding.entryIndex < 0 || binding.entryIndex >= m_parsedEntries.size()) {
            continue;
        }
        SshServerConfig cfg = SshConfigParser::toServerConfig(
            m_parsedEntries.at(binding.entryIndex), initialPath, configPath);
        if (cfg.isValid()) {
            result.append(std::move(cfg));
        }
    }
    return result;
}

void SshServerDialog::loadSshConfigFile(const QString &filePath)
{
    if (!m_configPathEdit || !m_configList) {
        return;
    }

    const QString targetPath = filePath.trimmed().isEmpty()
        ? SshConfigParser::defaultConfigPath()
        : filePath.trimmed();
    m_configPathEdit->setText(targetPath);

    m_lastParseError.clear();
    m_parsedEntries = SshConfigParser::parseFile(targetPath, &m_lastParseError);
    populateConfigList();
    updateActionState();
}

void SshServerDialog::populateConfigList()
{
    if (!m_configList) {
        return;
    }

    QSet<QString> existingKeys;
    if (m_sshService) {
        for (const SshServerConfig &existing : m_sshService->servers()) {
            if (!existing.configHost.isEmpty()) {
                existingKeys.insert(existing.configHost.toLower());
            }
            if (!existing.name.isEmpty()) {
                existingKeys.insert(existing.name.toLower());
            }
        }
    }

    m_configList->clear();
    m_hostRows.clear();

    const QFont mono = monospaceInputFont(m_configList);

    for (qsizetype i = 0; i < m_parsedEntries.size(); ++i) {
        const SshConfigEntry &entry = m_parsedEntries.at(i);
        const bool alreadyAdded = existingKeys.contains(entry.alias.toLower());

        auto *item = new QListWidgetItem(m_configList);
        item->setData(Qt::UserRole, static_cast<int>(i));
        item->setSizeHint(QSize(0, 54));

        auto *rowWidget = new QFrame(m_configList);
        rowWidget->setFrameShape(QFrame::NoFrame);
        rowWidget->setObjectName(QStringLiteral("sshConfigHostRow"));
        rowWidget->setProperty("checkedRow", false);
        rowWidget->setCursor(Qt::PointingHandCursor);

        auto *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(12, 7, 12, 7);
        rowLayout->setSpacing(10);

        auto *checkBox = new FluentCheckBox(rowWidget);
        checkBox->setObjectName(QStringLiteral("sshHostCheckBox"));
        checkBox->setCursor(Qt::PointingHandCursor);
        checkBox->setFocusPolicy(Qt::NoFocus);
        rowLayout->addWidget(checkBox, 0, Qt::AlignVCenter);

        auto *textCol = new QVBoxLayout();
        textCol->setContentsMargins(0, 0, 0, 0);
        textCol->setSpacing(2);

        auto *topLine = new QHBoxLayout();
        topLine->setContentsMargins(0, 0, 0, 0);
        topLine->setSpacing(6);
        auto *aliasLabel = new QLabel(entry.alias, rowWidget);
        aliasLabel->setObjectName(QStringLiteral("sshHostAliasLabel"));
        topLine->addWidget(aliasLabel);
        if (alreadyAdded) {
            auto *addedBadge = new QLabel(tr("已添加"), rowWidget);
            addedBadge->setObjectName(QStringLiteral("sshHostAddedBadge"));
            topLine->addWidget(addedBadge);
        }
        topLine->addStretch(1);
        textCol->addLayout(topLine);

        QString targetSummary = entry.user.isEmpty()
            ? entry.hostName
            : QStringLiteral("%1@%2").arg(entry.user, entry.hostName);
        if (entry.port != 22) {
            targetSummary += QStringLiteral(":%1").arg(entry.port);
        }
        auto *targetLabel = new QLabel(targetSummary, rowWidget);
        targetLabel->setObjectName(QStringLiteral("sshHostTargetLabel"));
        QFont smallMono = mono;
        if (smallMono.pointSize() > 1) {
            smallMono.setPointSize(smallMono.pointSize() - 1);
        }
        targetLabel->setFont(smallMono);
        textCol->addWidget(targetLabel);

        rowLayout->addLayout(textCol, 1);

        if (!entry.identityFile.isEmpty()) {
            auto *keyPill = new QLabel(QFileInfo(entry.identityFile).fileName(), rowWidget);
            keyPill->setObjectName(QStringLiteral("sshHostMetaPill"));
            keyPill->setFont(smallMono);
            rowLayout->addWidget(keyPill, 0, Qt::AlignVCenter);
        }
        if (!entry.proxyJump.isEmpty()) {
            auto *proxyPill = new QLabel(tr("跳板: %1").arg(entry.proxyJump), rowWidget);
            proxyPill->setObjectName(QStringLiteral("sshHostMetaPill"));
            rowLayout->addWidget(proxyPill, 0, Qt::AlignVCenter);
        } else if (!entry.proxyCommand.isEmpty()) {
            auto *proxyPill = new QLabel(QStringLiteral("ProxyCommand"), rowWidget);
            proxyPill->setObjectName(QStringLiteral("sshHostMetaPill"));
            rowLayout->addWidget(proxyPill, 0, Qt::AlignVCenter);
        }

        auto *tweakBtn = new QToolButton(rowWidget);
        tweakBtn->setObjectName(QStringLiteral("sshHostFillManualButton"));
        tweakBtn->setText(tr("微调"));
        tweakBtn->setToolTip(tr("填入手动配置页进行微调"));
        tweakBtn->setCursor(Qt::PointingHandCursor);
        tweakBtn->setFocusPolicy(Qt::NoFocus);
        rowLayout->addWidget(tweakBtn, 0, Qt::AlignVCenter);

        QStringList tipLines;
        tipLines << QStringLiteral("Host: %1").arg(entry.alias);
        tipLines << QStringLiteral("HostName: %1").arg(entry.hostName);
        if (!entry.user.isEmpty()) {
            tipLines << QStringLiteral("User: %1").arg(entry.user);
        }
        tipLines << QStringLiteral("Port: %1").arg(entry.port);
        if (!entry.identityFile.isEmpty()) {
            tipLines << QStringLiteral("IdentityFile: %1").arg(entry.identityFile);
        }
        if (!entry.proxyJump.isEmpty()) {
            tipLines << QStringLiteral("ProxyJump: %1").arg(entry.proxyJump);
        }
        if (!entry.proxyCommand.isEmpty()) {
            tipLines << QStringLiteral("ProxyCommand: %1").arg(entry.proxyCommand);
        }
        rowWidget->setToolTip(tipLines.join(QLatin1Char('\n')));

        m_configList->addItem(item);
        m_configList->setItemWidget(item, rowWidget);

        HostRowBinding binding{item, rowWidget, checkBox, i};
        m_hostRows.append(binding);

        const qsizetype rowIndex = m_hostRows.size() - 1;
        connect(checkBox, &QCheckBox::toggled, this, [this, rowIndex]() {
            if (rowIndex >= 0 && rowIndex < m_hostRows.size()) {
                updateHostRowVisualState(m_hostRows.at(rowIndex));
            }
            updateActionState();
        });
        connect(tweakBtn, &QToolButton::clicked, this, [this, i]() {
            fillManualFromEntry(i);
        });
    }

    applyConfigFilter();
}

void SshServerDialog::updateHostRowVisualState(const HostRowBinding &binding)
{
    if (!binding.rowWidget || !binding.checkBox) {
        return;
    }
    binding.rowWidget->setProperty("checkedRow", binding.checkBox->isChecked());
    binding.rowWidget->style()->unpolish(binding.rowWidget);
    binding.rowWidget->style()->polish(binding.rowWidget);
    binding.rowWidget->update();
}

void SshServerDialog::applyConfigFilter()
{
    if (!m_configList || !m_importListStack || !m_configEmptyLabel) {
        return;
    }

    const QString query = m_configFilterEdit ? m_configFilterEdit->text().trimmed() : QString();
    int visibleCount = 0;

    for (const HostRowBinding &binding : std::as_const(m_hostRows)) {
        if (!binding.item || binding.entryIndex < 0 || binding.entryIndex >= m_parsedEntries.size()) {
            continue;
        }
        const SshConfigEntry &entry = m_parsedEntries.at(binding.entryIndex);
        const bool matches = query.isEmpty() ||
            entry.alias.contains(query, Qt::CaseInsensitive) ||
            entry.hostName.contains(query, Qt::CaseInsensitive) ||
            entry.user.contains(query, Qt::CaseInsensitive);
        binding.item->setHidden(!matches);
        if (matches) {
            ++visibleCount;
        }
    }

    if (m_parsedEntries.isEmpty()) {
        m_configEmptyLabel->setText(m_lastParseError.isEmpty()
                                        ? tr("未找到可导入的 Host 配置")
                                        : m_lastParseError);
        m_importListStack->setCurrentWidget(m_configEmptyLabel);
    } else if (visibleCount == 0) {
        m_configEmptyLabel->setText(tr("没有匹配的 SSH Host 配置"));
        m_importListStack->setCurrentWidget(m_configEmptyLabel);
    } else {
        m_importListStack->setCurrentWidget(m_configList);
    }

    updateImportStatusBadge();
}

void SshServerDialog::updateImportStatusBadge()
{
    if (!m_configStatusLabel) {
        return;
    }
    if (!m_lastParseError.isEmpty() && m_parsedEntries.isEmpty()) {
        m_configStatusLabel->setText(tr("读取失败"));
        m_configStatusLabel->setToolTip(m_lastParseError);
        return;
    }
    int checkedCount = 0;
    for (const HostRowBinding &binding : std::as_const(m_hostRows)) {
        if (binding.checkBox && binding.checkBox->isChecked()) {
            ++checkedCount;
        }
    }
    m_configStatusLabel->setToolTip(QString());
    m_configStatusLabel->setText(
        tr("共 %1 项 · 已选 %2 项").arg(m_parsedEntries.size()).arg(checkedCount));
}

void SshServerDialog::fillManualFromEntry(qsizetype entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_parsedEntries.size()) {
        return;
    }

    const QString initialPath = (m_importInitialPathEdit && !m_importInitialPathEdit->text().trimmed().isEmpty())
        ? m_importInitialPathEdit->text().trimmed()
        : QStringLiteral("~");
    const SshServerConfig cfg = SshConfigParser::toServerConfig(
        m_parsedEntries.at(entryIndex),
        initialPath,
        m_configPathEdit ? m_configPathEdit->text().trimmed() : QString());

    populateManualFields(cfg);
    onAuthTypeChanged();
    setTestStatus(TestState::Idle, tr("未测试"));
    setCurrentTab(ManualTab);
}

void SshServerDialog::onAuthTypeChanged()
{
    const SshServerConfig::AuthType authType = selectedAuthType();
    if (m_authDetailStack) {
        int pageIdx = 0;
        if (authType == SshServerConfig::AuthType::KeyFile) {
            pageIdx = 1;
        } else if (authType == SshServerConfig::AuthType::Password) {
            pageIdx = 2;
        }
        m_authDetailStack->setCurrentIndex(pageIdx);
    }
    updateActionState();
}

void SshServerDialog::onBrowseKeyFile()
{
    const QString defaultDir = QDir(QDir::homePath()).filePath(QStringLiteral(".ssh"));
    const QString selected = QFileDialog::getOpenFileName(
        this,
        tr("选择 SSH 私钥文件"),
        QDir(defaultDir).exists() ? defaultDir : QDir::homePath());
    if (!selected.isEmpty()) {
        m_keyPathEdit->setText(selected);
    }
}

void SshServerDialog::onTestConnection()
{
    const SshServerConfig config = buildManualConfig();
    if (!config.isValid()) {
        setTestStatus(TestState::Error, tr("请先填写有效的主机地址与认证信息"));
        return;
    }

    cancelOngoingTest();

    m_testButton->setEnabled(false);
    setTestStatus(TestState::Testing, tr("正在测试连接…"));

    auto backend = m_sshService ? m_sshService->backend() : std::make_shared<SshBackend>();
    m_testCancelToken = std::make_shared<std::atomic_bool>(false);
    auto cancelToken = m_testCancelToken;

    QFuture<TestResult> future = QtConcurrent::run([backend, config, cancelToken]() {
        TestResult res;
        res.ok = backend->testConnection(config, &res.resolvedPath, &res.error, cancelToken);
        return res;
    });

    m_testWatcher = new QFutureWatcher<TestResult>(this);
    connect(m_testWatcher, &QFutureWatcher<TestResult>::finished, this, [this]() {
        if (!m_testWatcher) {
            return;
        }
        const TestResult res = m_testWatcher->result();
        m_testWatcher->deleteLater();
        m_testWatcher = nullptr;
        m_testCancelToken.reset();

        if (res.ok) {
            setTestStatus(TestState::Success, tr("连接成功 · %1").arg(res.resolvedPath));
        } else {
            setTestStatus(TestState::Error, tr("连接失败：%1").arg(res.error));
        }
        updateActionState();
    });
    m_testWatcher->setFuture(future);
}

void SshServerDialog::onBrowseConfigFile()
{
    const QString current = m_configPathEdit ? m_configPathEdit->text().trimmed() : QString();
    const QString startDir = current.isEmpty()
        ? QDir(QDir::homePath()).filePath(QStringLiteral(".ssh"))
        : QFileInfo(SshConfigParser::expandTilde(current)).absolutePath();
    const QString selected = QFileDialog::getOpenFileName(
        this,
        tr("选择 SSH 配置文件"),
        QDir(startDir).exists() ? startDir : QDir::homePath());
    if (!selected.isEmpty()) {
        loadSshConfigFile(selected);
    }
}

void SshServerDialog::onReloadConfigFile()
{
    if (m_configPathEdit) {
        loadSshConfigFile(m_configPathEdit->text());
    }
}

void SshServerDialog::onFilterTextChanged(const QString & /*text*/)
{
    applyConfigFilter();
}

void SshServerDialog::onSelectAllConfigHosts()
{
    for (const HostRowBinding &binding : std::as_const(m_hostRows)) {
        if (binding.item && !binding.item->isHidden() && binding.checkBox) {
            const QSignalBlocker blocker(binding.checkBox);
            binding.checkBox->setChecked(true);
            updateHostRowVisualState(binding);
        }
    }
    updateActionState();
}

void SshServerDialog::onClearConfigSelection()
{
    for (const HostRowBinding &binding : std::as_const(m_hostRows)) {
        if (binding.checkBox) {
            const QSignalBlocker blocker(binding.checkBox);
            binding.checkBox->setChecked(false);
            updateHostRowVisualState(binding);
        }
    }
    updateActionState();
}

void SshServerDialog::onConfirmClicked()
{
    cancelOngoingTest();

    if (currentTab() == ImportTab) {
        const QList<SshServerConfig> imported = buildImportedConfigs();
        if (imported.isEmpty()) {
            return;
        }
        m_resultServers = imported;
        accept();
        return;
    }

    const SshServerConfig manual = buildManualConfig();
    if (!manual.isValid()) {
        return;
    }
    m_resultServers = {manual};
    accept();
}

void SshServerDialog::updateActionState()
{
    const bool manualValid = buildManualConfig().isValid();
    if (m_testButton) {
        m_testButton->setEnabled(manualValid && m_testWatcher == nullptr);
    }

    const bool onImportTab = (currentTab() == ImportTab);
    if (m_footerManualLeft) {
        m_footerManualLeft->setVisible(!onImportTab);
    }
    if (m_footerImportHint) {
        m_footerImportHint->setVisible(onImportTab);
    }

    updateImportStatusBadge();

    if (onImportTab) {
        int checkedCount = 0;
        for (const HostRowBinding &binding : std::as_const(m_hostRows)) {
            if (binding.checkBox && binding.checkBox->isChecked()) {
                ++checkedCount;
            }
        }
        m_confirmButton->setText(checkedCount > 0
                                     ? tr("导入 (%1)").arg(checkedCount)
                                     : tr("导入"));
        m_confirmButton->setEnabled(checkedCount > 0);
    } else {
        m_confirmButton->setText(m_mode == Mode::Edit ? tr("保存修改") : tr("添加服务器"));
        m_confirmButton->setEnabled(manualValid);
    }
}

void SshServerDialog::cancelOngoingTest()
{
    if (m_testCancelToken) {
        m_testCancelToken->store(true, std::memory_order_relaxed);
    }
    if (m_testWatcher) {
        m_testWatcher->disconnect(this);
        m_testWatcher->deleteLater();
        m_testWatcher = nullptr;
    }
    m_testCancelToken.reset();
}
