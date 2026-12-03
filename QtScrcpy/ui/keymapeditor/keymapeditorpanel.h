#ifndef KEYMAPEDITORPANEL_H
#define KEYMAPEDITORPANEL_H

#include <QKeySequence>
#include <QPointer>
#include <QWidget>

#include "keymapeditordocument.h"

class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QHideEvent;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QShortcut;
class QSpinBox;

class KeymapEditorPanel : public QWidget
{
    Q_OBJECT
public:
    explicit KeymapEditorPanel(QWidget *parent = nullptr);
    ~KeymapEditorPanel() override;

    void setDocument(KeymapEditorDocument *document);
    void setSelectedNodeId(int nodeId);
    int selectedNodeId() const;
    void selectMultiStepIndex(int stepIndex);
    void setScriptDisplayName(const QString &displayName);
    void setCloseShortcut(const QKeySequence &shortcut);

signals:
    void nodeSelected(int nodeId);
    void saveRequested();
    void saveAsRequested();
    void discardRequested();
    void closeRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void applyTheme();
    void setFormRowVisible(QWidget *field, bool visible);
    void rebuildNodeList();
    void refreshSwitchKeyDisplay();
    void refreshSelection();
    void refreshPropertyVisibility(const KeymapEditorDocument::NodeInfo &info);
    void refreshPositionSpinBoxes(const KeymapEditorDocument::NodeInfo &info);
    void refreshAndroidKeyControls(const KeymapEditorDocument::NodeInfo &info);
    void refreshMultiStepControls(const KeymapEditorDocument::NodeInfo &info);
    void setRecordingState(bool enabled, int nodeId = -1, KeymapEditorDocument::KeyBindingField field = KeymapEditorDocument::BindingPrimary, const QString &title = QString());
    void applyRecordedJsonKey(const QString &jsonKey);
    void updateRecordingButtons();
    bool matchesCloseShortcut(const QKeyEvent *keyEvent) const;
    bool hasMouseMoveNode() const;

    QPointer<KeymapEditorDocument> m_document;
    int m_selectedNodeId = -1;
    int m_lastMultiStepNodeId = -1;
    int m_selectedStepIndex = -1;
    int m_recordingNodeId = -1;
    KeymapEditorDocument::KeyBindingField m_recordingField = KeymapEditorDocument::BindingPrimary;
    bool m_recordingActive = false;

    QLabel *m_titleLabel = nullptr;
    QLineEdit *m_switchKeyEdit = nullptr;
    QPushButton *m_switchKeyRecordBtn = nullptr;
    QFormLayout *m_formLayout = nullptr;
    QListWidget *m_nodeList = nullptr;
    QComboBox *m_addTypeBox = nullptr;
    QPushButton *m_addNodeBtn = nullptr;
    QPushButton *m_deleteNodeBtn = nullptr;
    QLineEdit *m_commentEdit = nullptr;
    QCheckBox *m_alwaysActiveCheck = nullptr;
    QCheckBox *m_switchMapCheck = nullptr;
    QCheckBox *m_reanchorSteerWheelCheck = nullptr;
    QCheckBox *m_reanchorReleaseOnTriggerUpCheck = nullptr;
    QCheckBox *m_reanchorReleaseOnSteerUpCheck = nullptr;
    QSpinBox *m_reanchorDelaySpin = nullptr;
    QCheckBox *m_steerDirectModeCheck = nullptr;

    QLineEdit *m_primaryKeyEdit = nullptr;
    QPushButton *m_primaryRecordBtn = nullptr;
    QLineEdit *m_leftKeyEdit = nullptr;
    QPushButton *m_leftRecordBtn = nullptr;
    QLineEdit *m_rightKeyEdit = nullptr;
    QPushButton *m_rightRecordBtn = nullptr;
    QLineEdit *m_upKeyEdit = nullptr;
    QPushButton *m_upRecordBtn = nullptr;
    QLineEdit *m_downKeyEdit = nullptr;
    QPushButton *m_downRecordBtn = nullptr;

    QDoubleSpinBox *m_leftOffsetSpin = nullptr;
    QDoubleSpinBox *m_rightOffsetSpin = nullptr;
    QDoubleSpinBox *m_upOffsetSpin = nullptr;
    QDoubleSpinBox *m_downOffsetSpin = nullptr;

    QDoubleSpinBox *m_speedRatioXSpin = nullptr;
    QDoubleSpinBox *m_speedRatioYSpin = nullptr;
    QCheckBox *m_smallEyesEnableCheck = nullptr;
    QLineEdit *m_smallEyesKeyEdit = nullptr;
    QPushButton *m_smallEyesRecordBtn = nullptr;

    QSpinBox *m_dragStartDelaySpin = nullptr;
    QDoubleSpinBox *m_dragSpeedSpin = nullptr;

    QComboBox *m_androidKeyPresetBox = nullptr;
    QSpinBox *m_androidKeySpin = nullptr;

    QDoubleSpinBox *m_primaryPosXSpin = nullptr;
    QDoubleSpinBox *m_primaryPosYSpin = nullptr;
    QDoubleSpinBox *m_secondaryPosXSpin = nullptr;
    QDoubleSpinBox *m_secondaryPosYSpin = nullptr;
    QDoubleSpinBox *m_smallEyesPosXSpin = nullptr;
    QDoubleSpinBox *m_smallEyesPosYSpin = nullptr;

    QWidget *m_multiStepContainer = nullptr;
    QListWidget *m_multiStepList = nullptr;
    QPushButton *m_addStepBtn = nullptr;
    QPushButton *m_removeStepBtn = nullptr;
    QPushButton *m_moveStepUpBtn = nullptr;
    QPushButton *m_moveStepDownBtn = nullptr;
    QSpinBox *m_multiStepDelaySpin = nullptr;
    QDoubleSpinBox *m_multiStepPosXSpin = nullptr;
    QDoubleSpinBox *m_multiStepPosYSpin = nullptr;

    QLabel *m_recordingHintLabel = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_saveAsBtn = nullptr;
    QPushButton *m_discardBtn = nullptr;
    QShortcut *m_closeShortcut = nullptr;
    QKeySequence m_closeKeySequence = QKeySequence(QStringLiteral("Ctrl+E"));
};

#endif // KEYMAPEDITORPANEL_H
