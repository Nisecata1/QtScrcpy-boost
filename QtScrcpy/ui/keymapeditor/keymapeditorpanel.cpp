#include "keymapeditorpanel.h"

#include <cmath>

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include "keymapkeycodec.h"
#include "thememanager.h"

#ifdef Q_OS_WIN32
#include "../../util/winutils.h"
#include <Windows.h>
#endif

namespace {
struct AndroidKeyPreset {
    const char *label;
    int code;
};

const AndroidKeyPreset kAndroidKeyPresets[] = {
    { "None (0)", AKEYCODE_UNKNOWN },
    { "Back (4)", AKEYCODE_BACK },
    { "Home (3)", AKEYCODE_HOME },
    { "App Switch (187)", AKEYCODE_APP_SWITCH },
    { "Menu (82)", AKEYCODE_MENU },
    { "Volume Up (24)", AKEYCODE_VOLUME_UP },
    { "Volume Down (25)", AKEYCODE_VOLUME_DOWN },
    { "Power (26)", AKEYCODE_POWER },
    { "Enter (66)", AKEYCODE_ENTER },
    { "Escape (111)", AKEYCODE_ESCAPE },
    { "Tab (61)", AKEYCODE_TAB },
    { "Delete / Backspace (67)", AKEYCODE_DEL },
    { "DPAD Up (19)", AKEYCODE_DPAD_UP },
    { "DPAD Down (20)", AKEYCODE_DPAD_DOWN },
    { "DPAD Left (21)", AKEYCODE_DPAD_LEFT },
    { "DPAD Right (22)", AKEYCODE_DPAD_RIGHT },
    { "DPAD Center (23)", AKEYCODE_DPAD_CENTER }
};

QString nodeTypeLabel(KeymapEditorDocument::NodeType type)
{
    switch (type) {
    case KeymapEditorDocument::NodeMouseMove:
        return QStringLiteral("Mouse Look");
    case KeymapEditorDocument::NodeClick:
        return QStringLiteral("Single Click");
    case KeymapEditorDocument::NodeClickTwice:
        return QStringLiteral("Double Click");
    case KeymapEditorDocument::NodeClickMulti:
        return QStringLiteral("Multi Click");
    case KeymapEditorDocument::NodeSteerWheel:
        return QStringLiteral("Steer Wheel");
    case KeymapEditorDocument::NodeDrag:
        return QStringLiteral("Drag");
    case KeymapEditorDocument::NodeAndroidKey:
        return QStringLiteral("Android Key");
    default:
        return QStringLiteral("Unknown");
    }
}

QString bindingDisplayToolTip(const QString &bindingName)
{
    return QObject::tr("%1显示当前已绑定的按键或鼠标键，不能直接输入；请使用右侧“Record”重新录制。").arg(bindingName);
}

QKeySequence normalizeSingleShortcut(const QKeySequence &shortcut)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    if (shortcut.isEmpty() || shortcut[0] == QKeyCombination()) {
        return QKeySequence();
    }
    return QKeySequence(shortcut[0]);
#else
    if (shortcut.isEmpty() || shortcut[0] == 0) {
        return QKeySequence();
    }
    return QKeySequence(shortcut[0]);
#endif
}

QString shortcutDisplayText(const QKeySequence &shortcut)
{
    return normalizeSingleShortcut(shortcut).toString(QKeySequence::NativeText).trimmed();
}

QString recordButtonToolTip(const QString &bindingName, bool listening, const QString &closeShortcutText)
{
    if (!listening) {
        return QObject::tr("Start recording %1. The next key or mouse button input will be written into this binding.")
            .arg(bindingName);
    }

    QString toolTip = QObject::tr("Listening for %1. Press any key or mouse button to record it.")
        .arg(bindingName);
    if (closeShortcutText.isEmpty()) {
        toolTip += QObject::tr("\nNo editor-close shortcut is currently configured.");
    } else {
        toolTip += QObject::tr("\nPress %1 to cancel and close the editor.").arg(closeShortcutText);
    }
    return toolTip;
}

bool isBareModifierKey(int key)
{
    switch (key) {
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
    case Qt::Key_AltGr:
        return true;
    default:
        return false;
    }
}

bool keyEventMatchesShortcut(const QKeyEvent *keyEvent, const QKeySequence &shortcut)
{
    if (!keyEvent) {
        return false;
    }

    const QKeySequence normalized = normalizeSingleShortcut(shortcut);
    if (normalized.isEmpty()) {
        return false;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return QKeySequence(keyEvent->keyCombination()) == normalized;
#else
    return QKeySequence(keyEvent->key() | keyEvent->modifiers()) == normalized;
#endif
}

QDoubleSpinBox *createNormalizedCoordSpinBox(QWidget *parent)
{
    QDoubleSpinBox *spin = new QDoubleSpinBox(parent);
    spin->setRange(0.0, 1.0);
    spin->setDecimals(4);
    spin->setSingleStep(0.005);
    return spin;
}

QDoubleSpinBox *createDoubleSpinBox(QWidget *parent, double minVal, double maxVal, int decimals, double step)
{
    QDoubleSpinBox *spin = new QDoubleSpinBox(parent);
    spin->setRange(minVal, maxVal);
    spin->setDecimals(decimals);
    spin->setSingleStep(step);
    return spin;
}

void syncDoubleSpinBoxValue(QDoubleSpinBox *spin, double value)
{
    if (!spin) {
        return;
    }
    const QSignalBlocker blocker(spin);
    if (std::abs(spin->value() - value) > 1e-6) {
        spin->setValue(value);
    }
}
} // namespace

KeymapEditorPanel::KeymapEditorPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("keymapEditorPanel"));
    setWindowFlags(windowFlags() | Qt::Tool | Qt::WindowTitleHint | Qt::WindowCloseButtonHint);
    setWindowModality(Qt::NonModal);
    setMinimumSize(340, 360);
    resize(380, 580);
    setWindowTitle(QStringLiteral("Keymap Editor"));
    setFocusPolicy(Qt::StrongFocus);

    QVBoxLayout *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(12, 12, 12, 12);
    rootLayout->setSpacing(8);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setText(QStringLiteral("Keymap Editor"));
    rootLayout->addWidget(m_titleLabel);

    auto makeRecordRow = [this](QLineEdit *&edit, QPushButton *&button, const QString &buttonText) -> QWidget * {
        QWidget *rowWidget = new QWidget(this);
        QHBoxLayout *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(6);
        edit = new QLineEdit(rowWidget);
        edit->setReadOnly(true);
        button = new QPushButton(buttonText, rowWidget);
        rowLayout->addWidget(edit, 1);
        rowLayout->addWidget(button);
        return rowWidget;
    };

    QHBoxLayout *switchKeyLayout = new QHBoxLayout();
    switchKeyLayout->setContentsMargins(0, 0, 0, 0);
    switchKeyLayout->setSpacing(6);
    QLabel *switchKeyLabel = new QLabel(tr("映射开关键："), this);
    QWidget *switchKeyRow = makeRecordRow(m_switchKeyEdit, m_switchKeyRecordBtn, QStringLiteral("Record"));
    switchKeyLabel->setBuddy(m_switchKeyEdit);
    m_switchKeyEdit->setToolTip(bindingDisplayToolTip(tr("全局映射开关键")));
    m_switchKeyRecordBtn->setToolTip(recordButtonToolTip(tr("全局映射开关键"), false, QString()));
    switchKeyLayout->addWidget(switchKeyLabel);
    switchKeyLayout->addWidget(switchKeyRow, 1);
    rootLayout->addLayout(switchKeyLayout);

    m_nodeList = new QListWidget(this);
    m_nodeList->setMinimumHeight(90);
    m_nodeList->setToolTip(tr("显示当前脚本里的所有节点。点击列表项可切换右侧属性编辑对象。"));
    rootLayout->addWidget(m_nodeList, 1);

    QHBoxLayout *addLayout = new QHBoxLayout();
    m_addTypeBox = new QComboBox(this);
    m_addTypeBox->addItem(nodeTypeLabel(KeymapEditorDocument::NodeClick), KeymapEditorDocument::NodeClick);
    m_addTypeBox->addItem(nodeTypeLabel(KeymapEditorDocument::NodeClickTwice), KeymapEditorDocument::NodeClickTwice);
    m_addTypeBox->addItem(nodeTypeLabel(KeymapEditorDocument::NodeClickMulti), KeymapEditorDocument::NodeClickMulti);
    m_addTypeBox->addItem(nodeTypeLabel(KeymapEditorDocument::NodeDrag), KeymapEditorDocument::NodeDrag);
    m_addTypeBox->addItem(nodeTypeLabel(KeymapEditorDocument::NodeSteerWheel), KeymapEditorDocument::NodeSteerWheel);
    m_addTypeBox->addItem(nodeTypeLabel(KeymapEditorDocument::NodeAndroidKey), KeymapEditorDocument::NodeAndroidKey);
    m_addTypeBox->addItem(nodeTypeLabel(KeymapEditorDocument::NodeMouseMove), KeymapEditorDocument::NodeMouseMove);
    m_addTypeBox->setToolTip(tr("选择要新增的节点类型。新增节点会出现在画面中心附近。"));
    m_addNodeBtn = new QPushButton(QStringLiteral("Add"), this);
    m_addNodeBtn->setToolTip(tr("按左侧类型新增一个节点，并自动选中新节点。"));
    addLayout->addWidget(m_addTypeBox, 1);
    addLayout->addWidget(m_addNodeBtn);
    rootLayout->addLayout(addLayout);

    m_deleteNodeBtn = new QPushButton(QStringLiteral("Delete Node"), this);
    m_deleteNodeBtn->setToolTip(tr("删除当前选中的节点。只读节点或不可删除节点不会允许执行。"));
    rootLayout->addWidget(m_deleteNodeBtn);

    QFrame *separator = new QFrame(this);
    separator->setProperty("themeSeparator", true);
    separator->setFrameShape(QFrame::HLine);
    rootLayout->addWidget(separator);

    QScrollArea *propScroll = new QScrollArea(this);
    propScroll->setWidgetResizable(true);
    propScroll->setFrameShape(QFrame::NoFrame);
    QWidget *propContainer = new QWidget(propScroll);
    m_formLayout = new QFormLayout(propContainer);
    m_formLayout->setContentsMargins(0, 0, 4, 0);
    m_formLayout->setLabelAlignment(Qt::AlignLeft);
    m_formLayout->setFormAlignment(Qt::AlignTop);

    m_commentEdit = new QLineEdit(propContainer);
    m_commentEdit->setToolTip(tr("编辑当前节点的备注说明。只在该节点支持注释且不是只读时可修改。"));
    m_formLayout->addRow(QStringLiteral("Comment"), m_commentEdit);

    m_alwaysActiveCheck = new QCheckBox(QStringLiteral("Always Active"), propContainer);
    m_alwaysActiveCheck->setToolTip(tr("让当前节点始终保持激活，不受常规切换状态影响。只有支持该属性的节点才会显示。"));
    m_formLayout->addRow(QString(), m_alwaysActiveCheck);

    m_switchMapCheck = new QCheckBox(QStringLiteral("Switch Map"), propContainer);
    m_switchMapCheck->setToolTip(tr("把当前节点作为切换映射用的开关。只有支持该属性的节点才会显示。"));
    m_formLayout->addRow(QString(), m_switchMapCheck);

    m_reanchorSteerWheelCheck = new QCheckBox(tr("触发时重锚定方向盘中心"), propContainer);
    m_reanchorSteerWheelCheck->setToolTip(tr("按下该点击键时，若方向盘处于激活状态，将方向盘临时中心重锚定到当前触点坐标（适用于走蓄期间全方向对称调整落点）。仅对当前脚本中的该节点生效。"));
    m_formLayout->addRow(QString(), m_reanchorSteerWheelCheck);

    m_reanchorReleaseOnTriggerUpCheck = new QCheckBox(tr("松开触发键时释放方向盘"), propContainer);
    m_reanchorReleaseOnTriggerUpCheck->setToolTip(tr("仅勾选此项时，松开该触发键即释放方向盘触点（松开全部方向键期间保持按住并回到临时中心）；若与下方选项同时勾选，则需触发键与全部方向键均松开后才释放。"));
    m_formLayout->addRow(QString(), m_reanchorReleaseOnTriggerUpCheck);

    m_reanchorReleaseOnSteerUpCheck = new QCheckBox(tr("松开全部方向键时释放方向盘"), propContainer);
    m_reanchorReleaseOnSteerUpCheck->setToolTip(tr("仅勾选此项时，松开全部方向键即释放方向盘触点；若与上方选项同时勾选，则需触发键与全部方向键均松开后才释放。若两项均取消勾选，运行时自动兜底为两者均松开后释放。"));
    m_formLayout->addRow(QString(), m_reanchorReleaseOnSteerUpCheck);

    m_reanchorDelaySpin = new QSpinBox(propContainer);
    m_reanchorDelaySpin->setRange(0, 5000);
    m_reanchorDelaySpin->setSingleStep(50);
    m_reanchorDelaySpin->setToolTip(tr("触发键持续按住达到该毫秒数后，才执行方向盘中心重锚定并接管释放条件；设为 0 表示按下立即生效。若在延迟时间内提前松开触发键，则仅视作普通点按，不会中断方向键移动。"));
    m_formLayout->addRow(tr("重锚定触发延迟 (ms)"), m_reanchorDelaySpin);

    m_formLayout->addRow(QStringLiteral("Primary Key"), makeRecordRow(m_primaryKeyEdit, m_primaryRecordBtn, QStringLiteral("Record")));
    m_formLayout->addRow(QStringLiteral("Left Key"), makeRecordRow(m_leftKeyEdit, m_leftRecordBtn, QStringLiteral("Record")));
    m_formLayout->addRow(QStringLiteral("Right Key"), makeRecordRow(m_rightKeyEdit, m_rightRecordBtn, QStringLiteral("Record")));
    m_formLayout->addRow(QStringLiteral("Up Key"), makeRecordRow(m_upKeyEdit, m_upRecordBtn, QStringLiteral("Record")));
    m_formLayout->addRow(QStringLiteral("Down Key"), makeRecordRow(m_downKeyEdit, m_downRecordBtn, QStringLiteral("Record")));
    m_primaryKeyEdit->setToolTip(bindingDisplayToolTip(tr("主键位")));
    m_leftKeyEdit->setToolTip(bindingDisplayToolTip(tr("左方向键位")));
    m_rightKeyEdit->setToolTip(bindingDisplayToolTip(tr("右方向键位")));
    m_upKeyEdit->setToolTip(bindingDisplayToolTip(tr("上方向键位")));
    m_downKeyEdit->setToolTip(bindingDisplayToolTip(tr("下方向键位")));
    m_primaryRecordBtn->setToolTip(recordButtonToolTip(tr("主键位"), false, QString()));
    m_leftRecordBtn->setToolTip(recordButtonToolTip(tr("左方向键位"), false, QString()));
    m_rightRecordBtn->setToolTip(recordButtonToolTip(tr("右方向键位"), false, QString()));
    m_upRecordBtn->setToolTip(recordButtonToolTip(tr("上方向键位"), false, QString()));
    m_downRecordBtn->setToolTip(recordButtonToolTip(tr("下方向键位"), false, QString()));

    m_leftOffsetSpin = createDoubleSpinBox(propContainer, 0.001, 1.0, 4, 0.01);
    m_rightOffsetSpin = createDoubleSpinBox(propContainer, 0.001, 1.0, 4, 0.01);
    m_upOffsetSpin = createDoubleSpinBox(propContainer, 0.001, 1.0, 4, 0.01);
    m_downOffsetSpin = createDoubleSpinBox(propContainer, 0.001, 1.0, 4, 0.01);
    m_leftOffsetSpin->setToolTip(tr("方向盘向左滑动偏移比例，范围 0.001~1.0。"));
    m_rightOffsetSpin->setToolTip(tr("方向盘向右滑动偏移比例，范围 0.001~1.0。"));
    m_upOffsetSpin->setToolTip(tr("方向盘向上滑动偏移比例，范围 0.001~1.0。"));
    m_downOffsetSpin->setToolTip(tr("方向盘向下滑动偏移比例，范围 0.001~1.0。"));
    m_formLayout->addRow(QStringLiteral("Left Offset"), m_leftOffsetSpin);
    m_formLayout->addRow(QStringLiteral("Right Offset"), m_rightOffsetSpin);
    m_formLayout->addRow(QStringLiteral("Up Offset"), m_upOffsetSpin);
    m_formLayout->addRow(QStringLiteral("Down Offset"), m_downOffsetSpin);

    m_steerDirectModeCheck = new QCheckBox(tr("方向盘无噪声直达模式"), propContainer);
    m_steerDirectModeCheck->setToolTip(tr("启用后该方向盘忽略全局 userdata.ini 的平滑与随机噪声配置，固定以最高速度与零噪声收敛到目标坐标。仅对当前脚本生效。"));
    m_formLayout->addRow(QString(), m_steerDirectModeCheck);

    m_speedRatioXSpin = createDoubleSpinBox(propContainer, 0.001, 100.0, 3, 0.1);
    m_speedRatioYSpin = createDoubleSpinBox(propContainer, 0.001, 100.0, 3, 0.1);
    m_speedRatioXSpin->setToolTip(tr("视角移动水平灵敏度比例，最小值 0.001。"));
    m_speedRatioYSpin->setToolTip(tr("视角移动垂直灵敏度比例，最小值 0.001。"));
    m_formLayout->addRow(QStringLiteral("Speed Ratio X"), m_speedRatioXSpin);
    m_formLayout->addRow(QStringLiteral("Speed Ratio Y"), m_speedRatioYSpin);

    m_smallEyesEnableCheck = new QCheckBox(QStringLiteral("Enable Small Eyes"), propContainer);
    m_smallEyesEnableCheck->setToolTip(tr("启用或停用鼠标视角节点的小眼睛自由视角功能。"));
    m_formLayout->addRow(QString(), m_smallEyesEnableCheck);

    m_formLayout->addRow(QStringLiteral("Small Eyes Key"), makeRecordRow(m_smallEyesKeyEdit, m_smallEyesRecordBtn, QStringLiteral("Record")));
    m_smallEyesKeyEdit->setToolTip(bindingDisplayToolTip(tr("小眼睛键位")));
    m_smallEyesRecordBtn->setToolTip(recordButtonToolTip(tr("小眼睛键位"), false, QString()));

    auto makePosPairRow = [this, propContainer](QDoubleSpinBox *&xSpin, QDoubleSpinBox *&ySpin, const QString &tipPrefix) -> QWidget * {
        QWidget *rowWidget = new QWidget(propContainer);
        QHBoxLayout *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(4);
        xSpin = createNormalizedCoordSpinBox(rowWidget);
        ySpin = createNormalizedCoordSpinBox(rowWidget);
        xSpin->setToolTip(tr("%1 X 归一化坐标（0.0000~1.0000）。").arg(tipPrefix));
        ySpin->setToolTip(tr("%1 Y 归一化坐标（0.0000~1.0000）。").arg(tipPrefix));
        rowLayout->addWidget(new QLabel(QStringLiteral("X:"), rowWidget));
        rowLayout->addWidget(xSpin, 1);
        rowLayout->addWidget(new QLabel(QStringLiteral("Y:"), rowWidget));
        rowLayout->addWidget(ySpin, 1);
        return rowWidget;
    };

    m_formLayout->addRow(QStringLiteral("Small Eyes Pos"), makePosPairRow(m_smallEyesPosXSpin, m_smallEyesPosYSpin, tr("小眼睛")));

    m_dragStartDelaySpin = new QSpinBox(propContainer);
    m_dragStartDelaySpin->setRange(0, 60000);
    m_dragStartDelaySpin->setSingleStep(10);
    m_dragStartDelaySpin->setToolTip(tr("按下后等待多少毫秒再开始滑动，0 表示立即滑动。"));
    m_formLayout->addRow(QStringLiteral("Start Delay (ms)"), m_dragStartDelaySpin);

    m_dragSpeedSpin = createDoubleSpinBox(propContainer, 0.0, 1.0, 2, 0.05);
    m_dragSpeedSpin->setToolTip(tr("拖拽滑动速度，范围 0.00~1.00，1.00 表示最快。"));
    m_formLayout->addRow(QStringLiteral("Drag Speed"), m_dragSpeedSpin);

    m_androidKeyPresetBox = new QComboBox(propContainer);
    const int presetCount = static_cast<int>(sizeof(kAndroidKeyPresets) / sizeof(kAndroidKeyPresets[0]));
    for (int i = 0; i < presetCount; ++i) {
        m_androidKeyPresetBox->addItem(QString::fromUtf8(kAndroidKeyPresets[i].label), kAndroidKeyPresets[i].code);
    }
    m_androidKeyPresetBox->addItem(QStringLiteral("Custom"), -1);
    m_androidKeyPresetBox->setToolTip(tr("选择常用 Android 系统按键编码，或直接修改下方整数值。对于点击类节点，0 表示不附加系统按键。"));
    m_formLayout->addRow(QStringLiteral("Android Key Preset"), m_androidKeyPresetBox);

    m_androidKeySpin = new QSpinBox(propContainer);
    m_androidKeySpin->setRange(0, 500);
    m_androidKeySpin->setToolTip(tr("设置当前节点发送的 Android KeyCode 数值（0~500）。对于点击/双击节点，0 表示不附加系统按键。"));
    m_formLayout->addRow(QStringLiteral("Android Key Code"), m_androidKeySpin);

    m_formLayout->addRow(QStringLiteral("Primary Pos"), makePosPairRow(m_primaryPosXSpin, m_primaryPosYSpin, tr("主位置")));
    m_formLayout->addRow(QStringLiteral("End Pos"), makePosPairRow(m_secondaryPosXSpin, m_secondaryPosYSpin, tr("终点位置")));

    m_multiStepContainer = new QWidget(propContainer);
    QVBoxLayout *multiStepLayout = new QVBoxLayout(m_multiStepContainer);
    multiStepLayout->setContentsMargins(0, 0, 0, 0);
    multiStepLayout->setSpacing(4);

    m_multiStepList = new QListWidget(m_multiStepContainer);
    m_multiStepList->setMinimumHeight(80);
    m_multiStepList->setMaximumHeight(110);
    m_multiStepList->setToolTip(tr("显示当前多点连击节点的所有执行步骤。点击任意步骤或拖动画面标记均可编辑该步延时与坐标。"));
    multiStepLayout->addWidget(m_multiStepList);

    QHBoxLayout *stepBtnLayout = new QHBoxLayout();
    stepBtnLayout->setContentsMargins(0, 0, 0, 0);
    stepBtnLayout->setSpacing(4);
    m_addStepBtn = new QPushButton(QStringLiteral("Add"), m_multiStepContainer);
    m_removeStepBtn = new QPushButton(QStringLiteral("Remove"), m_multiStepContainer);
    m_moveStepUpBtn = new QPushButton(QStringLiteral("Up"), m_multiStepContainer);
    m_moveStepDownBtn = new QPushButton(QStringLiteral("Down"), m_multiStepContainer);
    m_addStepBtn->setToolTip(tr("在列表末尾新增一个连击步骤（最多 50 步）。"));
    m_removeStepBtn->setToolTip(tr("删除当前选中的连击步骤（至少保留 1 步）。"));
    m_moveStepUpBtn->setToolTip(tr("将当前步骤在执行顺序中上移一位。"));
    m_moveStepDownBtn->setToolTip(tr("将当前步骤在执行顺序中下移一位。"));
    stepBtnLayout->addWidget(m_addStepBtn);
    stepBtnLayout->addWidget(m_removeStepBtn);
    stepBtnLayout->addWidget(m_moveStepUpBtn);
    stepBtnLayout->addWidget(m_moveStepDownBtn);
    multiStepLayout->addLayout(stepBtnLayout);

    QHBoxLayout *stepDelayLayout = new QHBoxLayout();
    stepDelayLayout->setContentsMargins(0, 0, 0, 0);
    stepDelayLayout->setSpacing(4);
    m_multiStepDelaySpin = new QSpinBox(m_multiStepContainer);
    m_multiStepDelaySpin->setRange(0, 60000);
    m_multiStepDelaySpin->setSingleStep(10);
    m_multiStepDelaySpin->setToolTip(tr("设置当前步骤相对于按键触发时的等待延时（毫秒）。"));
    stepDelayLayout->addWidget(new QLabel(QStringLiteral("Delay (ms):"), m_multiStepContainer));
    stepDelayLayout->addWidget(m_multiStepDelaySpin, 1);
    multiStepLayout->addLayout(stepDelayLayout);

    QHBoxLayout *stepPosLayout = new QHBoxLayout();
    stepPosLayout->setContentsMargins(0, 0, 0, 0);
    stepPosLayout->setSpacing(4);
    m_multiStepPosXSpin = createNormalizedCoordSpinBox(m_multiStepContainer);
    m_multiStepPosYSpin = createNormalizedCoordSpinBox(m_multiStepContainer);
    m_multiStepPosXSpin->setToolTip(tr("当前步骤的归一化 X 坐标（0.0000~1.0000）。"));
    m_multiStepPosYSpin->setToolTip(tr("当前步骤的归一化 Y 坐标（0.0000~1.0000）。"));
    stepPosLayout->addWidget(new QLabel(QStringLiteral("X:"), m_multiStepContainer));
    stepPosLayout->addWidget(m_multiStepPosXSpin, 1);
    stepPosLayout->addWidget(new QLabel(QStringLiteral("Y:"), m_multiStepContainer));
    stepPosLayout->addWidget(m_multiStepPosYSpin, 1);
    multiStepLayout->addLayout(stepPosLayout);

    m_formLayout->addRow(QStringLiteral("Click Steps"), m_multiStepContainer);

    propScroll->setWidget(propContainer);
    rootLayout->addWidget(propScroll, 2);

    m_recordingHintLabel = new QLabel(this);
    m_recordingHintLabel->hide();
    rootLayout->addWidget(m_recordingHintLabel);

    QHBoxLayout *bottomLayout = new QHBoxLayout();
    m_saveBtn = new QPushButton(QStringLiteral("Save && Apply"), this);
    m_saveAsBtn = new QPushButton(QStringLiteral("Save As..."), this);
    m_discardBtn = new QPushButton(QStringLiteral("Discard"), this);
    m_saveBtn->setToolTip(tr("保存当前脚本修改并立即重新应用到当前视频窗口。"));
    m_saveAsBtn->setToolTip(tr("将当前键位脚本另存为新的 .json 文件并绑定到当前视频窗口。"));
    m_discardBtn->setToolTip(tr("放弃尚未保存的修改，恢复到上次已应用的脚本内容。"));
    bottomLayout->addWidget(m_saveBtn, 1);
    bottomLayout->addWidget(m_saveAsBtn, 1);
    bottomLayout->addWidget(m_discardBtn, 1);
    rootLayout->addLayout(bottomLayout);

    connect(m_nodeList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || !m_document || row >= m_document->nodeInfos().size()) {
            m_selectedNodeId = -1;
            emit nodeSelected(-1);
            refreshSelection();
            return;
        }
        const QVector<KeymapEditorDocument::NodeInfo> nodes = m_document->nodeInfos();
        m_selectedNodeId = nodes.at(row).id;
        emit nodeSelected(m_selectedNodeId);
        refreshSelection();
    });

    connect(m_addNodeBtn, &QPushButton::clicked, this, [this]() {
        if (!m_document) {
            return;
        }
        const KeymapEditorDocument::NodeType type = static_cast<KeymapEditorDocument::NodeType>(m_addTypeBox->currentData().toInt());
        const int nodeId = m_document->createNode(type, QPointF(0.5, 0.5));
        if (nodeId >= 0) {
            setSelectedNodeId(nodeId);
        }
    });
    connect(m_deleteNodeBtn, &QPushButton::clicked, this, [this]() {
        if (!m_document || m_selectedNodeId < 0) {
            return;
        }
        if (m_document->deleteNode(m_selectedNodeId)) {
            m_selectedNodeId = -1;
            emit nodeSelected(-1);
        }
    });
    connect(m_commentEdit, &QLineEdit::textEdited, this, [this](const QString &text) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setComment(m_selectedNodeId, text);
        }
    });
    connect(m_alwaysActiveCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setAlwaysActive(m_selectedNodeId, checked);
        }
    });
    connect(m_switchMapCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setSwitchMap(m_selectedNodeId, checked);
        }
    });
    connect(m_reanchorSteerWheelCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setReanchorSteerWheel(m_selectedNodeId, checked);
        }
    });
    auto connectReanchorReleaseChanged = [this](bool) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setReanchorReleaseConditions(
                m_selectedNodeId,
                m_reanchorReleaseOnTriggerUpCheck->isChecked(),
                m_reanchorReleaseOnSteerUpCheck->isChecked());
        }
    };
    connect(m_reanchorReleaseOnTriggerUpCheck, &QCheckBox::toggled, this, connectReanchorReleaseChanged);
    connect(m_reanchorReleaseOnSteerUpCheck, &QCheckBox::toggled, this, connectReanchorReleaseChanged);
    connect(m_reanchorDelaySpin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int value) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setReanchorDelayMs(m_selectedNodeId, value);
        }
    });
    connect(m_steerDirectModeCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setSteerWheelDirectMode(m_selectedNodeId, checked);
        }
    });

    connect(m_androidKeyPresetBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (!m_document || m_selectedNodeId < 0 || index < 0) {
            return;
        }
        const int code = m_androidKeyPresetBox->itemData(index).toInt();
        if (code >= 0) {
            m_document->setAndroidKey(m_selectedNodeId, code);
        }
    });
    connect(m_androidKeySpin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int value) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setAndroidKey(m_selectedNodeId, value);
        }
    });

    auto connectSteerOffsetChanged = [this](QDoubleSpinBox *spin) {
        connect(spin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, [this](double) {
            if (!m_document || m_selectedNodeId < 0) {
                return;
            }
            m_document->setSteerWheelOffsets(
                m_selectedNodeId,
                m_leftOffsetSpin->value(),
                m_rightOffsetSpin->value(),
                m_upOffsetSpin->value(),
                m_downOffsetSpin->value());
        });
    };
    connectSteerOffsetChanged(m_leftOffsetSpin);
    connectSteerOffsetChanged(m_rightOffsetSpin);
    connectSteerOffsetChanged(m_upOffsetSpin);
    connectSteerOffsetChanged(m_downOffsetSpin);

    auto connectMouseSpeedChanged = [this](QDoubleSpinBox *spin) {
        connect(spin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, [this](double) {
            if (!m_document || m_selectedNodeId < 0) {
                return;
            }
            m_document->setMouseMoveSpeed(
                m_selectedNodeId,
                m_speedRatioXSpin->value(),
                m_speedRatioYSpin->value());
        });
    };
    connectMouseSpeedChanged(m_speedRatioXSpin);
    connectMouseSpeedChanged(m_speedRatioYSpin);

    connect(m_smallEyesEnableCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_document && m_selectedNodeId >= 0) {
            m_document->setSmallEyesEnabled(m_selectedNodeId, checked);
        }
    });

    auto connectDragParamChanged = [this]() {
        if (!m_document || m_selectedNodeId < 0) {
            return;
        }
        m_document->setDragParams(m_selectedNodeId, m_dragStartDelaySpin->value(), m_dragSpeedSpin->value());
    };
    connect(m_dragStartDelaySpin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [connectDragParamChanged](int) {
        connectDragParamChanged();
    });
    connect(m_dragSpeedSpin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, [connectDragParamChanged](double) {
        connectDragParamChanged();
    });

    auto connectPosPairChanged = [this](QDoubleSpinBox *xSpin, QDoubleSpinBox *ySpin, KeymapEditorDocument::HandleRole role) {
        auto applyPos = [this, xSpin, ySpin, role](double) {
            if (!m_document || m_selectedNodeId < 0) {
                return;
            }
            m_document->setHandlePosition(m_selectedNodeId, role, QPointF(xSpin->value(), ySpin->value()));
        };
        connect(xSpin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, applyPos);
        connect(ySpin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, applyPos);
    };
    connectPosPairChanged(m_primaryPosXSpin, m_primaryPosYSpin, KeymapEditorDocument::HandlePrimaryPos);
    connectPosPairChanged(m_secondaryPosXSpin, m_secondaryPosYSpin, KeymapEditorDocument::HandleSecondaryPos);
    connectPosPairChanged(m_smallEyesPosXSpin, m_smallEyesPosYSpin, KeymapEditorDocument::HandleSmallEyesPos);

    connect(m_multiStepList, &QListWidget::currentRowChanged, this, [this](int row) {
        m_selectedStepIndex = row;
        if (!m_document || m_selectedNodeId < 0) {
            return;
        }
        refreshMultiStepControls(m_document->nodeInfo(m_selectedNodeId));
    });
    connect(m_addStepBtn, &QPushButton::clicked, this, [this]() {
        if (!m_document || m_selectedNodeId < 0) {
            return;
        }
        const KeymapEditorDocument::NodeInfo info = m_document->nodeInfo(m_selectedNodeId);
        QPointF anchor(0.5, 0.5);
        if (!info.clickSteps.isEmpty()) {
            const QPointF last = info.clickSteps.last().pos;
            anchor = QPointF(qBound(0.0, last.x() + 0.04, 1.0), last.y());
        }
        const int newIdx = m_document->addClickMultiStep(m_selectedNodeId, 100, anchor);
        if (newIdx >= 0) {
            m_selectedStepIndex = newIdx;
            refreshMultiStepControls(m_document->nodeInfo(m_selectedNodeId));
        }
    });
    connect(m_removeStepBtn, &QPushButton::clicked, this, [this]() {
        if (!m_document || m_selectedNodeId < 0 || m_selectedStepIndex < 0) {
            return;
        }
        const int target = m_selectedStepIndex;
        if (m_document->removeClickMultiStep(m_selectedNodeId, target)) {
            const KeymapEditorDocument::NodeInfo updated = m_document->nodeInfo(m_selectedNodeId);
            m_selectedStepIndex = updated.clickSteps.isEmpty() ? -1 : qMin(target, updated.clickSteps.size() - 1);
            refreshMultiStepControls(updated);
        }
    });
    connect(m_moveStepUpBtn, &QPushButton::clicked, this, [this]() {
        if (!m_document || m_selectedNodeId < 0 || m_selectedStepIndex <= 0) {
            return;
        }
        const int target = m_selectedStepIndex - 1;
        if (m_document->moveClickMultiStep(m_selectedNodeId, m_selectedStepIndex, target)) {
            m_selectedStepIndex = target;
            refreshMultiStepControls(m_document->nodeInfo(m_selectedNodeId));
        }
    });
    connect(m_moveStepDownBtn, &QPushButton::clicked, this, [this]() {
        if (!m_document || m_selectedNodeId < 0 || m_selectedStepIndex < 0) {
            return;
        }
        const int target = m_selectedStepIndex + 1;
        if (m_document->moveClickMultiStep(m_selectedNodeId, m_selectedStepIndex, target)) {
            m_selectedStepIndex = target;
            refreshMultiStepControls(m_document->nodeInfo(m_selectedNodeId));
        }
    });
    connect(m_multiStepDelaySpin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int delayMs) {
        if (!m_document || m_selectedNodeId < 0 || m_selectedStepIndex < 0) {
            return;
        }
        m_document->setClickMultiStepDelay(m_selectedNodeId, m_selectedStepIndex, delayMs);
    });
    auto applyMultiStepPos = [this](double) {
        if (!m_document || m_selectedNodeId < 0 || m_selectedStepIndex < 0) {
            return;
        }
        m_document->setClickMultiStepPos(
            m_selectedNodeId,
            m_selectedStepIndex,
            QPointF(m_multiStepPosXSpin->value(), m_multiStepPosYSpin->value()));
    };
    connect(m_multiStepPosXSpin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, applyMultiStepPos);
    connect(m_multiStepPosYSpin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, applyMultiStepPos);

    connect(m_switchKeyRecordBtn, &QPushButton::clicked, this, [this]() {
        setRecordingState(true, -1, KeymapEditorDocument::BindingSwitchKey, QStringLiteral("Press key or mouse button for switch key"));
    });
    connect(m_primaryRecordBtn, &QPushButton::clicked, this, [this]() {
        setRecordingState(true, m_selectedNodeId, KeymapEditorDocument::BindingPrimary, QStringLiteral("Press key or mouse button for primary binding"));
    });
    connect(m_leftRecordBtn, &QPushButton::clicked, this, [this]() {
        setRecordingState(true, m_selectedNodeId, KeymapEditorDocument::BindingSteerLeft, QStringLiteral("Press key or mouse button for left binding"));
    });
    connect(m_rightRecordBtn, &QPushButton::clicked, this, [this]() {
        setRecordingState(true, m_selectedNodeId, KeymapEditorDocument::BindingSteerRight, QStringLiteral("Press key or mouse button for right binding"));
    });
    connect(m_upRecordBtn, &QPushButton::clicked, this, [this]() {
        setRecordingState(true, m_selectedNodeId, KeymapEditorDocument::BindingSteerUp, QStringLiteral("Press key or mouse button for up binding"));
    });
    connect(m_downRecordBtn, &QPushButton::clicked, this, [this]() {
        setRecordingState(true, m_selectedNodeId, KeymapEditorDocument::BindingSteerDown, QStringLiteral("Press key or mouse button for down binding"));
    });
    connect(m_smallEyesRecordBtn, &QPushButton::clicked, this, [this]() {
        setRecordingState(true, m_selectedNodeId, KeymapEditorDocument::BindingSmallEyes, QStringLiteral("Press key or mouse button for smallEyes binding"));
    });

    connect(m_saveBtn, &QPushButton::clicked, this, &KeymapEditorPanel::saveRequested);
    connect(m_saveAsBtn, &QPushButton::clicked, this, &KeymapEditorPanel::saveAsRequested);
    connect(m_discardBtn, &QPushButton::clicked, this, &KeymapEditorPanel::discardRequested);

    setCloseShortcut(m_closeKeySequence);

    connect(&ThemeManager::getInstance(), &ThemeManager::themeChanged, this, [this]() {
        applyTheme();
    });
    applyTheme();
    refreshSelection();
}

KeymapEditorPanel::~KeymapEditorPanel()
{
    setRecordingState(false);
}

void KeymapEditorPanel::setDocument(KeymapEditorDocument *document)
{
    if (m_document == document) {
        return;
    }

    if (m_document) {
        disconnect(m_document, nullptr, this, nullptr);
    }

    m_document = document;
    if (m_document) {
        connect(m_document, &KeymapEditorDocument::documentReset, this, &KeymapEditorPanel::rebuildNodeList);
        connect(m_document, &KeymapEditorDocument::nodeListChanged, this, &KeymapEditorPanel::rebuildNodeList);
        connect(m_document, &KeymapEditorDocument::switchKeyChanged, this, [this](const QString &) {
            refreshSwitchKeyDisplay();
        });
        connect(m_document, &KeymapEditorDocument::nodeChanged, this, [this](int nodeId) {
            if (nodeId == m_selectedNodeId) {
                refreshSelection();
            }
            rebuildNodeList();
        });
        connect(m_document, &KeymapEditorDocument::dirtyChanged, this, [this](bool dirty) {
            m_saveBtn->setText(dirty ? QStringLiteral("Save && Apply *") : QStringLiteral("Save && Apply"));
        });
    }
    rebuildNodeList();
}

void KeymapEditorPanel::setSelectedNodeId(int nodeId)
{
    if (m_selectedNodeId == nodeId) {
        return;
    }
    m_selectedNodeId = nodeId;
    rebuildNodeList();
    refreshSelection();
}

int KeymapEditorPanel::selectedNodeId() const
{
    return m_selectedNodeId;
}

void KeymapEditorPanel::selectMultiStepIndex(int stepIndex)
{
    m_selectedStepIndex = stepIndex;
    if (m_document && m_selectedNodeId >= 0) {
        const KeymapEditorDocument::NodeInfo info = m_document->nodeInfo(m_selectedNodeId);
        if (info.supportsClickMultiSteps) {
            refreshMultiStepControls(info);
        }
    }
}

void KeymapEditorPanel::setScriptDisplayName(const QString &displayName)
{
    const QString title = displayName.isEmpty() ? QStringLiteral("Keymap Editor") : QStringLiteral("Keymap Editor - %1").arg(displayName);
    m_titleLabel->setText(title);
    setWindowTitle(title);
}

void KeymapEditorPanel::setCloseShortcut(const QKeySequence &shortcut)
{
    m_closeKeySequence = normalizeSingleShortcut(shortcut);

    if (m_closeShortcut) {
        delete m_closeShortcut;
        m_closeShortcut = nullptr;
    }

    if (!m_closeKeySequence.isEmpty()) {
        m_closeShortcut = new QShortcut(m_closeKeySequence, this);
        m_closeShortcut->setAutoRepeat(false);
        connect(m_closeShortcut, &QShortcut::activated, this, [this]() {
            setRecordingState(false);
            emit closeRequested();
        });
    }

    updateRecordingButtons();
}

bool KeymapEditorPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_recordingActive) {
        return QWidget::eventFilter(watched, event);
    }
    if (m_recordingField != KeymapEditorDocument::BindingSwitchKey && m_recordingNodeId < 0) {
        return QWidget::eventFilter(watched, event);
    }

    switch (event->type()) {
    case QEvent::ShortcutOverride: {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        if (isBareModifierKey(keyEvent->key())) {
            return false;
        }
        if (matchesCloseShortcut(keyEvent)) {
            event->accept();
            return false;
        }
        event->accept();
        return true;
    }
    case QEvent::KeyPress: {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        if (isBareModifierKey(keyEvent->key())) {
            return false;
        }
        if (matchesCloseShortcut(keyEvent)) {
            setRecordingState(false);
            emit closeRequested();
            event->accept();
            return true;
        }
        if (keyEvent->isAutoRepeat()) {
            event->accept();
            return true;
        }
        const QString jsonKey = KeymapKeyCodec::encodeKey(keyEvent->key());
        if (!jsonKey.isEmpty()) {
            applyRecordedJsonKey(jsonKey);
        }
        event->accept();
        return true;
    }
    case QEvent::KeyRelease: {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        if (isBareModifierKey(keyEvent->key())) {
            return false;
        }
        event->accept();
        return true;
    }
    case QEvent::MouseButtonPress: {
        QWidget *watchedWidget = qobject_cast<QWidget *>(watched);
        if (!watched || !watched->isWidgetType()) {
            return QWidget::eventFilter(watched, event);
        }
        if (watchedWidget && (watchedWidget == this || this->isAncestorOf(watchedWidget))) {
            return QWidget::eventFilter(watched, event);
        }
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        const QString jsonKey = KeymapKeyCodec::encodeMouseButton(static_cast<int>(mouseEvent->button()));
        if (!jsonKey.isEmpty()) {
            applyRecordedJsonKey(jsonKey);
        }
        event->accept();
        return true;
    }
    case QEvent::MouseButtonRelease: {
        QWidget *watchedWidget = qobject_cast<QWidget *>(watched);
        if (!watched || !watched->isWidgetType()) {
            return QWidget::eventFilter(watched, event);
        }
        if (watchedWidget && (watchedWidget == this || this->isAncestorOf(watchedWidget))) {
            return QWidget::eventFilter(watched, event);
        }
        event->accept();
        return true;
    }
    default:
        break;
    }

    return QWidget::eventFilter(watched, event);
}

void KeymapEditorPanel::hideEvent(QHideEvent *event)
{
    setRecordingState(false);
    QWidget::hideEvent(event);
}

void KeymapEditorPanel::closeEvent(QCloseEvent *event)
{
    setRecordingState(false);
    emit closeRequested();
    if (event) {
        event->ignore();
    }
}

void KeymapEditorPanel::applyTheme()
{
    ThemeManager &themeManager = ThemeManager::getInstance();
    const bool darkTheme = themeManager.isDarkTheme();
    setStyleSheet(themeManager.keymapEditorPanelStyleSheet());

#ifdef Q_OS_WIN32
    WinUtils::setDarkBorderToWindow((HWND)winId(), darkTheme);
#endif
}

void KeymapEditorPanel::rebuildNodeList()
{
    const QSignalBlocker blocker(m_nodeList);
    m_nodeList->clear();
    refreshSwitchKeyDisplay();

    if (!m_document) {
        m_addNodeBtn->setEnabled(false);
        m_saveBtn->setEnabled(false);
        m_saveAsBtn->setEnabled(false);
        refreshSelection();
        return;
    }

    const QVector<KeymapEditorDocument::NodeInfo> nodes = m_document->nodeInfos();
    int selectedRow = -1;
    for (int i = 0; i < nodes.size(); ++i) {
        const KeymapEditorDocument::NodeInfo &info = nodes.at(i);
        QListWidgetItem *item = new QListWidgetItem(QStringLiteral("[%1] %2%3")
            .arg(info.typeName, info.displayName, info.readOnly ? QStringLiteral(" (read-only)") : QString()), m_nodeList);
        item->setData(Qt::UserRole, info.id);
        if (info.id == m_selectedNodeId) {
            selectedRow = i;
        }
    }
    if (selectedRow >= 0) {
        m_nodeList->setCurrentRow(selectedRow);
    }
    m_addNodeBtn->setEnabled(true);
    m_saveBtn->setEnabled(true);
    m_saveAsBtn->setEnabled(true);
    refreshSelection();
}

void KeymapEditorPanel::refreshSwitchKeyDisplay()
{
    if (!m_switchKeyEdit || !m_switchKeyRecordBtn) {
        return;
    }
    const bool hasDoc = m_document && m_document->hasLoadedDocument();
    m_switchKeyEdit->setText(hasDoc ? KeymapKeyCodec::displayStringForJsonKey(m_document->switchKey()) : QString());
    m_switchKeyRecordBtn->setEnabled(hasDoc);
}

void KeymapEditorPanel::refreshSelection()
{
    refreshSwitchKeyDisplay();

    KeymapEditorDocument::NodeInfo info;
    if (m_document && m_selectedNodeId >= 0) {
        info = m_document->nodeInfo(m_selectedNodeId);
    }

    if (!info.supportsClickMultiSteps) {
        m_lastMultiStepNodeId = -1;
        m_selectedStepIndex = -1;
    } else if (info.id != m_lastMultiStepNodeId) {
        m_lastMultiStepNodeId = info.id;
        m_selectedStepIndex = info.clickSteps.isEmpty() ? -1 : 0;
    }

    const bool hasSelection = info.id >= 0;
    {
        const QSignalBlocker commentBlocker(m_commentEdit);
        if (m_commentEdit->text() != info.comment) {
            m_commentEdit->setText(info.comment);
        }
    }
    {
        const QSignalBlocker alwaysActiveBlocker(m_alwaysActiveCheck);
        m_alwaysActiveCheck->setChecked(info.alwaysActive);
    }
    {
        const QSignalBlocker switchMapBlocker(m_switchMapCheck);
        m_switchMapCheck->setChecked(info.switchMap);
    }
    {
        const QSignalBlocker reanchorBlocker(m_reanchorSteerWheelCheck);
        m_reanchorSteerWheelCheck->setChecked(info.reanchorSteerWheel);
    }
    {
        const QSignalBlocker triggerUpBlocker(m_reanchorReleaseOnTriggerUpCheck);
        m_reanchorReleaseOnTriggerUpCheck->setChecked(info.reanchorReleaseOnTriggerUp);
    }
    {
        const QSignalBlocker steerUpBlocker(m_reanchorReleaseOnSteerUpCheck);
        m_reanchorReleaseOnSteerUpCheck->setChecked(info.reanchorReleaseOnSteerUp);
    }
    {
        const QSignalBlocker reanchorDelayBlocker(m_reanchorDelaySpin);
        m_reanchorDelaySpin->setValue(info.reanchorDelayMs);
    }
    {
        const QSignalBlocker steerDirectBlocker(m_steerDirectModeCheck);
        m_steerDirectModeCheck->setChecked(info.steerDirectMode);
    }

    m_primaryKeyEdit->setText(KeymapKeyCodec::displayStringForJsonKey(info.primaryKey));
    m_leftKeyEdit->setText(KeymapKeyCodec::displayStringForJsonKey(info.leftKey));
    m_rightKeyEdit->setText(KeymapKeyCodec::displayStringForJsonKey(info.rightKey));
    m_upKeyEdit->setText(KeymapKeyCodec::displayStringForJsonKey(info.upKey));
    m_downKeyEdit->setText(KeymapKeyCodec::displayStringForJsonKey(info.downKey));

    syncDoubleSpinBoxValue(m_leftOffsetSpin, info.leftOffset);
    syncDoubleSpinBoxValue(m_rightOffsetSpin, info.rightOffset);
    syncDoubleSpinBoxValue(m_upOffsetSpin, info.upOffset);
    syncDoubleSpinBoxValue(m_downOffsetSpin, info.downOffset);

    syncDoubleSpinBoxValue(m_speedRatioXSpin, info.speedRatioX);
    syncDoubleSpinBoxValue(m_speedRatioYSpin, info.speedRatioY);
    {
        const QSignalBlocker smallEyesBlocker(m_smallEyesEnableCheck);
        m_smallEyesEnableCheck->setChecked(info.smallEyesEnabled);
    }
    m_smallEyesKeyEdit->setText(info.smallEyesEnabled
        ? KeymapKeyCodec::displayStringForJsonKey(info.smallEyesKey)
        : QString());

    {
        const QSignalBlocker dragDelayBlocker(m_dragStartDelaySpin);
        m_dragStartDelaySpin->setValue(info.startDelay);
    }
    syncDoubleSpinBoxValue(m_dragSpeedSpin, info.dragSpeed);

    refreshAndroidKeyControls(info);
    refreshPositionSpinBoxes(info);
    refreshMultiStepControls(info);
    refreshPropertyVisibility(info);

    m_deleteNodeBtn->setEnabled(hasSelection && info.canDelete);
    m_primaryRecordBtn->setEnabled(hasSelection && info.supportsPrimaryKey && !info.readOnly);
    m_leftRecordBtn->setEnabled(hasSelection && info.supportsDirectionalKeys && !info.readOnly);
    m_rightRecordBtn->setEnabled(hasSelection && info.supportsDirectionalKeys && !info.readOnly);
    m_upRecordBtn->setEnabled(hasSelection && info.supportsDirectionalKeys && !info.readOnly);
    m_downRecordBtn->setEnabled(hasSelection && info.supportsDirectionalKeys && !info.readOnly);
    m_smallEyesRecordBtn->setEnabled(hasSelection && info.supportsMouseMoveParams && info.smallEyesEnabled && !info.readOnly);
    updateRecordingButtons();
}

void KeymapEditorPanel::setFormRowVisible(QWidget *field, bool visible)
{
    if (!field) {
        return;
    }

    if (m_formLayout) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
        m_formLayout->setRowVisible(field, visible);
        return;
#else
        if (QWidget *label = m_formLayout->labelForField(field)) {
            label->setVisible(visible);
        }
#endif
    }
    field->setVisible(visible);
}

void KeymapEditorPanel::refreshPropertyVisibility(const KeymapEditorDocument::NodeInfo &info)
{
    const bool hasSelection = info.id >= 0;
    const bool editable = hasSelection && !info.readOnly;

    m_commentEdit->setEnabled(editable && info.supportsComment);
    setFormRowVisible(m_commentEdit, hasSelection && info.supportsComment);

    setFormRowVisible(m_alwaysActiveCheck, hasSelection && info.supportsAlwaysActive);
    m_alwaysActiveCheck->setEnabled(editable && info.supportsAlwaysActive);

    setFormRowVisible(m_switchMapCheck, hasSelection && info.supportsSwitchMap);
    m_switchMapCheck->setEnabled(editable && info.supportsSwitchMap);

    setFormRowVisible(m_reanchorSteerWheelCheck, hasSelection && info.supportsReanchorSteerWheel);
    m_reanchorSteerWheelCheck->setEnabled(editable && info.supportsReanchorSteerWheel);

    const bool showReanchorReleaseOptions = hasSelection && info.supportsReanchorSteerWheel && info.reanchorSteerWheel;
    setFormRowVisible(m_reanchorReleaseOnTriggerUpCheck, showReanchorReleaseOptions);
    setFormRowVisible(m_reanchorReleaseOnSteerUpCheck, showReanchorReleaseOptions);
    setFormRowVisible(m_reanchorDelaySpin, showReanchorReleaseOptions);
    m_reanchorReleaseOnTriggerUpCheck->setEnabled(editable && showReanchorReleaseOptions);
    m_reanchorReleaseOnSteerUpCheck->setEnabled(editable && showReanchorReleaseOptions);
    m_reanchorDelaySpin->setEnabled(editable && showReanchorReleaseOptions);

    setFormRowVisible(m_primaryKeyEdit->parentWidget(), hasSelection && info.supportsPrimaryKey);
    setFormRowVisible(m_leftKeyEdit->parentWidget(), hasSelection && info.supportsDirectionalKeys);
    setFormRowVisible(m_rightKeyEdit->parentWidget(), hasSelection && info.supportsDirectionalKeys);
    setFormRowVisible(m_upKeyEdit->parentWidget(), hasSelection && info.supportsDirectionalKeys);
    setFormRowVisible(m_downKeyEdit->parentWidget(), hasSelection && info.supportsDirectionalKeys);

    const bool showSteerOffsets = hasSelection && info.supportsSteerOffsets;
    setFormRowVisible(m_leftOffsetSpin, showSteerOffsets);
    setFormRowVisible(m_rightOffsetSpin, showSteerOffsets);
    setFormRowVisible(m_upOffsetSpin, showSteerOffsets);
    setFormRowVisible(m_downOffsetSpin, showSteerOffsets);
    m_leftOffsetSpin->setEnabled(editable && info.supportsSteerOffsets);
    m_rightOffsetSpin->setEnabled(editable && info.supportsSteerOffsets);
    m_upOffsetSpin->setEnabled(editable && info.supportsSteerOffsets);
    m_downOffsetSpin->setEnabled(editable && info.supportsSteerOffsets);

    setFormRowVisible(m_steerDirectModeCheck, hasSelection && info.supportsSteerDirectMode);
    m_steerDirectModeCheck->setEnabled(editable && info.supportsSteerDirectMode);

    const bool showMouseMove = hasSelection && info.supportsMouseMoveParams;
    const bool showSmallEyesFields = showMouseMove && info.smallEyesEnabled;
    setFormRowVisible(m_speedRatioXSpin, showMouseMove);
    setFormRowVisible(m_speedRatioYSpin, showMouseMove);
    setFormRowVisible(m_smallEyesEnableCheck, showMouseMove);
    setFormRowVisible(m_smallEyesKeyEdit->parentWidget(), showSmallEyesFields);
    setFormRowVisible(m_smallEyesPosXSpin->parentWidget(), showSmallEyesFields && info.hasSmallEyesPos);
    m_speedRatioXSpin->setEnabled(editable && info.supportsMouseMoveParams);
    m_speedRatioYSpin->setEnabled(editable && info.supportsMouseMoveParams);
    m_smallEyesEnableCheck->setEnabled(editable && info.supportsMouseMoveParams);
    m_smallEyesPosXSpin->setEnabled(editable && showSmallEyesFields);
    m_smallEyesPosYSpin->setEnabled(editable && showSmallEyesFields);

    const bool showDrag = hasSelection && info.supportsDragParams;
    setFormRowVisible(m_dragStartDelaySpin, showDrag);
    setFormRowVisible(m_dragSpeedSpin, showDrag);
    m_dragStartDelaySpin->setEnabled(editable && info.supportsDragParams);
    m_dragSpeedSpin->setEnabled(editable && info.supportsDragParams);

    const bool showAndroidKey = hasSelection && info.supportsAndroidKey;
    setFormRowVisible(m_androidKeyPresetBox, showAndroidKey);
    setFormRowVisible(m_androidKeySpin, showAndroidKey);
    m_androidKeyPresetBox->setEnabled(editable && info.supportsAndroidKey);
    m_androidKeySpin->setEnabled(editable && info.supportsAndroidKey);

    const bool showPrimaryPos = hasSelection && info.hasPrimaryPos;
    const bool showSecondaryPos = hasSelection && info.hasSecondaryPos;
    setFormRowVisible(m_primaryPosXSpin->parentWidget(), showPrimaryPos);
    setFormRowVisible(m_secondaryPosXSpin->parentWidget(), showSecondaryPos);
    m_primaryPosXSpin->setEnabled(editable && info.hasPrimaryPos);
    m_primaryPosYSpin->setEnabled(editable && info.hasPrimaryPos);
    m_secondaryPosXSpin->setEnabled(editable && info.hasSecondaryPos);
    m_secondaryPosYSpin->setEnabled(editable && info.hasSecondaryPos);

    const bool showMultiSteps = hasSelection && info.supportsClickMultiSteps;
    setFormRowVisible(m_multiStepContainer, showMultiSteps);
    m_multiStepContainer->setEnabled(editable && info.supportsClickMultiSteps);
}

void KeymapEditorPanel::refreshPositionSpinBoxes(const KeymapEditorDocument::NodeInfo &info)
{
    syncDoubleSpinBoxValue(m_primaryPosXSpin, info.hasPrimaryPos ? info.primaryPos.x() : 0.0);
    syncDoubleSpinBoxValue(m_primaryPosYSpin, info.hasPrimaryPos ? info.primaryPos.y() : 0.0);
    syncDoubleSpinBoxValue(m_secondaryPosXSpin, info.hasSecondaryPos ? info.secondaryPos.x() : 0.0);
    syncDoubleSpinBoxValue(m_secondaryPosYSpin, info.hasSecondaryPos ? info.secondaryPos.y() : 0.0);
    syncDoubleSpinBoxValue(m_smallEyesPosXSpin, info.hasSmallEyesPos ? info.smallEyesPos.x() : 0.0);
    syncDoubleSpinBoxValue(m_smallEyesPosYSpin, info.hasSmallEyesPos ? info.smallEyesPos.y() : 0.0);
}

void KeymapEditorPanel::refreshAndroidKeyControls(const KeymapEditorDocument::NodeInfo &info)
{
    const QSignalBlocker spinBlocker(m_androidKeySpin);
    const QSignalBlocker presetBlocker(m_androidKeyPresetBox);

    m_androidKeySpin->setValue(info.androidKey);
    int matchedPresetIndex = -1;
    int customIndex = -1;
    for (int i = 0; i < m_androidKeyPresetBox->count(); ++i) {
        const int code = m_androidKeyPresetBox->itemData(i).toInt();
        if (code == info.androidKey) {
            matchedPresetIndex = i;
            break;
        }
        if (code < 0) {
            customIndex = i;
        }
    }
    if (matchedPresetIndex >= 0) {
        m_androidKeyPresetBox->setCurrentIndex(matchedPresetIndex);
    } else if (customIndex >= 0) {
        m_androidKeyPresetBox->setCurrentIndex(customIndex);
    }
}

void KeymapEditorPanel::refreshMultiStepControls(const KeymapEditorDocument::NodeInfo &info)
{
    const QSignalBlocker listBlocker(m_multiStepList);
    m_multiStepList->clear();

    if (!info.supportsClickMultiSteps || info.clickSteps.isEmpty()) {
        m_selectedStepIndex = -1;
        m_addStepBtn->setEnabled(info.supportsClickMultiSteps && !info.readOnly);
        m_removeStepBtn->setEnabled(false);
        m_moveStepUpBtn->setEnabled(false);
        m_moveStepDownBtn->setEnabled(false);
        m_multiStepDelaySpin->setEnabled(false);
        m_multiStepPosXSpin->setEnabled(false);
        m_multiStepPosYSpin->setEnabled(false);
        return;
    }

    if (m_selectedStepIndex < 0 || m_selectedStepIndex >= info.clickSteps.size()) {
        m_selectedStepIndex = 0;
    }

    for (int i = 0; i < info.clickSteps.size(); ++i) {
        const KeymapEditorDocument::DelayClickStep &step = info.clickSteps.at(i);
        m_multiStepList->addItem(QStringLiteral("#%1  %2 ms  (%3, %4)")
            .arg(i + 1)
            .arg(step.delay)
            .arg(step.pos.x(), 0, 'f', 3)
            .arg(step.pos.y(), 0, 'f', 3));
    }
    m_multiStepList->setCurrentRow(m_selectedStepIndex);

    const KeymapEditorDocument::DelayClickStep &selectedStep = info.clickSteps.at(m_selectedStepIndex);
    {
        const QSignalBlocker delayBlocker(m_multiStepDelaySpin);
        m_multiStepDelaySpin->setValue(selectedStep.delay);
    }
    syncDoubleSpinBoxValue(m_multiStepPosXSpin, selectedStep.pos.x());
    syncDoubleSpinBoxValue(m_multiStepPosYSpin, selectedStep.pos.y());

    const bool editable = !info.readOnly;
    m_addStepBtn->setEnabled(editable && info.clickSteps.size() < MAX_DELAY_CLICK_NODES);
    m_removeStepBtn->setEnabled(editable && info.clickSteps.size() > 1 && m_selectedStepIndex >= 0);
    m_moveStepUpBtn->setEnabled(editable && m_selectedStepIndex > 0);
    m_moveStepDownBtn->setEnabled(editable && m_selectedStepIndex >= 0 && m_selectedStepIndex + 1 < info.clickSteps.size());
    m_multiStepDelaySpin->setEnabled(editable);
    m_multiStepPosXSpin->setEnabled(editable);
    m_multiStepPosYSpin->setEnabled(editable);
}

void KeymapEditorPanel::setRecordingState(bool enabled, int nodeId, KeymapEditorDocument::KeyBindingField field, const QString &title)
{
    if (!enabled) {
        if (m_recordingActive) {
            qApp->removeEventFilter(this);
        }
        m_recordingActive = false;
        m_recordingNodeId = -1;
        m_recordingField = KeymapEditorDocument::BindingPrimary;
        m_recordingHintLabel->hide();
        m_recordingHintLabel->clear();
        updateRecordingButtons();
        return;
    }

    if (!m_document || (field != KeymapEditorDocument::BindingSwitchKey && nodeId < 0)) {
        return;
    }

    setRecordingState(false);
    m_recordingNodeId = nodeId;
    m_recordingField = field;
    m_recordingActive = true;
    m_recordingHintLabel->setText(title);
    m_recordingHintLabel->show();
    updateRecordingButtons();
    QTimer::singleShot(0, this, [this]() {
        if (m_recordingActive) {
            qApp->installEventFilter(this);
        }
    });
}

void KeymapEditorPanel::applyRecordedJsonKey(const QString &jsonKey)
{
    if (!m_document || !m_recordingActive) {
        return;
    }
    if (m_recordingField != KeymapEditorDocument::BindingSwitchKey && m_recordingNodeId < 0) {
        return;
    }
    m_document->setKeyBinding(m_recordingNodeId, m_recordingField, jsonKey);
    setRecordingState(false);
}

void KeymapEditorPanel::updateRecordingButtons()
{
    const QString idleText = QStringLiteral("Record");
    const bool switchListening = m_recordingActive && m_recordingField == KeymapEditorDocument::BindingSwitchKey;
    const bool primaryListening = m_recordingActive && m_recordingField == KeymapEditorDocument::BindingPrimary;
    const bool leftListening = m_recordingActive && m_recordingField == KeymapEditorDocument::BindingSteerLeft;
    const bool rightListening = m_recordingActive && m_recordingField == KeymapEditorDocument::BindingSteerRight;
    const bool upListening = m_recordingActive && m_recordingField == KeymapEditorDocument::BindingSteerUp;
    const bool downListening = m_recordingActive && m_recordingField == KeymapEditorDocument::BindingSteerDown;
    const bool smallEyesListening = m_recordingActive && m_recordingField == KeymapEditorDocument::BindingSmallEyes;

    m_switchKeyRecordBtn->setText(switchListening ? QStringLiteral("Listening...") : idleText);
    m_primaryRecordBtn->setText(primaryListening ? QStringLiteral("Listening...") : idleText);
    m_leftRecordBtn->setText(leftListening ? QStringLiteral("Listening...") : idleText);
    m_rightRecordBtn->setText(rightListening ? QStringLiteral("Listening...") : idleText);
    m_upRecordBtn->setText(upListening ? QStringLiteral("Listening...") : idleText);
    m_downRecordBtn->setText(downListening ? QStringLiteral("Listening...") : idleText);
    m_smallEyesRecordBtn->setText(smallEyesListening ? QStringLiteral("Listening...") : idleText);

    const QString closeShortcutText = shortcutDisplayText(m_closeKeySequence);
    m_switchKeyRecordBtn->setToolTip(recordButtonToolTip(tr("全局映射开关键"), switchListening, closeShortcutText));
    m_primaryRecordBtn->setToolTip(recordButtonToolTip(tr("主键位"), primaryListening, closeShortcutText));
    m_leftRecordBtn->setToolTip(recordButtonToolTip(tr("左方向键位"), leftListening, closeShortcutText));
    m_rightRecordBtn->setToolTip(recordButtonToolTip(tr("右方向键位"), rightListening, closeShortcutText));
    m_upRecordBtn->setToolTip(recordButtonToolTip(tr("上方向键位"), upListening, closeShortcutText));
    m_downRecordBtn->setToolTip(recordButtonToolTip(tr("下方向键位"), downListening, closeShortcutText));
    m_smallEyesRecordBtn->setToolTip(recordButtonToolTip(tr("小眼睛键位"), smallEyesListening, closeShortcutText));
}

bool KeymapEditorPanel::matchesCloseShortcut(const QKeyEvent *keyEvent) const
{
    return keyEventMatchesShortcut(keyEvent, m_closeKeySequence);
}

bool KeymapEditorPanel::hasMouseMoveNode() const
{
    if (!m_document) {
        return false;
    }
    const QVector<KeymapEditorDocument::NodeInfo> nodes = m_document->nodeInfos();
    for (int i = 0; i < nodes.size(); ++i) {
        if (nodes.at(i).type == KeymapEditorDocument::NodeMouseMove) {
            return true;
        }
    }
    return false;
}
