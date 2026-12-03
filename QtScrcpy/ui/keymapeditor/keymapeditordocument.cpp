#include "keymapeditordocument.h"

#include <cmath>

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include "keymapkeycodec.h"

namespace {
constexpr double kNormalizedPrecision = 1000000.0;
constexpr double kDefaultSmallEyesX = 0.65;
constexpr double kDefaultSmallEyesY = 0.35;

QString primaryJsonKeyForNode(const QJsonObject &object)
{
    return object.value(QStringLiteral("key")).toString();
}

double roundDecimal(double value)
{
    return std::round(value * kNormalizedPrecision) / kNormalizedPrecision;
}

double roundNormalizedComponent(double value)
{
    return roundDecimal(qBound(0.0, value, 1.0));
}

QPointF readPosObject(const QJsonObject &parent, const QString &fieldName, const QPointF &fallback = QPointF(0.5, 0.5))
{
    if (!parent.contains(fieldName) || !parent.value(fieldName).isObject()) {
        return fallback;
    }
    const QJsonObject pos = parent.value(fieldName).toObject();
    return QPointF(pos.value(QStringLiteral("x")).toDouble(fallback.x()),
                   pos.value(QStringLiteral("y")).toDouble(fallback.y()));
}

QJsonObject buildDefaultSmallEyesObject(const QPointF &pos)
{
    QJsonObject posObj;
    posObj.insert(QStringLiteral("x"), roundNormalizedComponent(pos.x()));
    posObj.insert(QStringLiteral("y"), roundNormalizedComponent(pos.y()));

    QJsonObject smallEyes;
    smallEyes.insert(QStringLiteral("type"), QStringLiteral("KMT_CLICK"));
    smallEyes.insert(QStringLiteral("key"), QStringLiteral("Key_Alt"));
    smallEyes.insert(QStringLiteral("pos"), posObj);
    smallEyes.insert(QStringLiteral("switchMap"), false);
    return smallEyes;
}
} // namespace

KeymapEditorDocument::KeymapEditorDocument(QObject *parent)
    : QObject(parent)
{
}

QString KeymapEditorDocument::createEmptyTemplateJson(const QString &switchKey)
{
    KeyMap::ActionType actionType = KeyMap::AT_INVALID;
    int actionValue = Qt::Key_unknown;
    const QString effectiveSwitchKey = KeymapKeyCodec::decodeJsonKey(switchKey.trimmed(), actionType, actionValue)
        ? switchKey.trimmed()
        : QStringLiteral("Key_QuoteLeft");

    QJsonObject root;
    root.insert(QStringLiteral("switchKey"), effectiveSwitchKey);
    root.insert(QStringLiteral("keyMapNodes"), QJsonArray());
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool KeymapEditorDocument::loadFromJson(const QString &json, const QString &filePath, const QString &displayName, QString *errorString)
{
    clear();

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (errorString) {
            *errorString = parseError.error != QJsonParseError::NoError
                ? parseError.errorString()
                : QStringLiteral("Root JSON must be an object");
        }
        return false;
    }

    m_rootObject = document.object();
    m_filePath = filePath;
    m_displayName = displayName;

    if (m_rootObject.contains(QStringLiteral("mouseMoveMap")) && m_rootObject.value(QStringLiteral("mouseMoveMap")).isObject()) {
        NodeEntry entry;
        entry.id = m_nextNodeId++;
        entry.rootNode = true;
        entry.object = m_rootObject.value(QStringLiteral("mouseMoveMap")).toObject();
        entry.type = parseNodeType(entry.object);
        if (entry.type == NodeUnknown) {
            entry.type = NodeMouseMove;
        }
        entry.readOnly = false;
        m_entries.push_back(entry);
    }

    const QJsonArray nodes = m_rootObject.value(QStringLiteral("keyMapNodes")).toArray();
    for (int index = 0; index < nodes.size(); ++index) {
        if (!nodes.at(index).isObject()) {
            continue;
        }
        NodeEntry entry;
        entry.id = m_nextNodeId++;
        entry.object = nodes.at(index).toObject();
        entry.type = parseNodeType(entry.object);
        entry.readOnly = !supportsEditing(entry.type);
        m_entries.push_back(entry);
    }

    m_dirty = false;
    emit documentReset();
    emit nodeListChanged();
    emit switchKeyChanged(switchKey());
    emit dirtyChanged(false);
    return true;
}

bool KeymapEditorDocument::writeJsonToFile(const QString &targetPath, QString *errorString) const
{
    if (targetPath.trimmed().isEmpty()) {
        if (errorString) {
            *errorString = QStringLiteral("Script file path is empty");
        }
        return false;
    }

    QSaveFile saveFile(targetPath);
    if (!saveFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorString) {
            *errorString = saveFile.errorString();
        }
        return false;
    }

    const QByteArray encoded = toJsonString().toUtf8();
    if (saveFile.write(encoded) != encoded.size()) {
        if (errorString) {
            *errorString = saveFile.errorString();
        }
        return false;
    }

    if (!saveFile.commit()) {
        if (errorString) {
            *errorString = saveFile.errorString();
        }
        return false;
    }

    return true;
}

bool KeymapEditorDocument::save(QString *errorString)
{
    if (!writeJsonToFile(m_filePath, errorString)) {
        return false;
    }
    setDirty(false);
    return true;
}

bool KeymapEditorDocument::saveAs(const QString &filePath, const QString &displayName, QString *errorString)
{
    const QString trimmedPath = filePath.trimmed();
    if (!writeJsonToFile(trimmedPath, errorString)) {
        return false;
    }
    m_filePath = trimmedPath;
    m_displayName = displayName.trimmed().isEmpty() ? QFileInfo(trimmedPath).fileName() : displayName;
    setDirty(false);
    return true;
}

QString KeymapEditorDocument::toJsonString() const
{
    QJsonObject root = m_rootObject;
    if (root.value(QStringLiteral("switchKey")).toString().trimmed().isEmpty()) {
        root.insert(QStringLiteral("switchKey"), QStringLiteral("Key_QuoteLeft"));
    }

    bool hasMouseMove = false;
    QJsonArray keyMapNodes;

    for (int i = 0; i < m_entries.size(); ++i) {
        const NodeEntry &entry = m_entries.at(i);
        if (entry.rootNode) {
            root.insert(QStringLiteral("mouseMoveMap"), entry.object);
            hasMouseMove = true;
        } else {
            keyMapNodes.push_back(entry.object);
        }
    }

    if (!hasMouseMove) {
        root.remove(QStringLiteral("mouseMoveMap"));
    }
    root.insert(QStringLiteral("keyMapNodes"), keyMapNodes);

    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

QString KeymapEditorDocument::filePath() const
{
    return m_filePath;
}

QString KeymapEditorDocument::displayName() const
{
    return m_displayName;
}

bool KeymapEditorDocument::isDirty() const
{
    return m_dirty;
}

bool KeymapEditorDocument::hasLoadedDocument() const
{
    return !m_filePath.isEmpty() || !m_entries.isEmpty() || !m_rootObject.isEmpty();
}

QString KeymapEditorDocument::switchKey() const
{
    const QString key = m_rootObject.value(QStringLiteral("switchKey")).toString().trimmed();
    return key.isEmpty() ? QStringLiteral("Key_QuoteLeft") : key;
}

QVector<KeymapEditorDocument::NodeInfo> KeymapEditorDocument::nodeInfos() const
{
    QVector<NodeInfo> nodes;
    nodes.reserve(m_entries.size());
    for (int i = 0; i < m_entries.size(); ++i) {
        nodes.push_back(buildNodeInfo(m_entries.at(i)));
    }
    return nodes;
}

QVector<KeymapEditorDocument::HandleInfo> KeymapEditorDocument::handleInfos(int selectedNodeId) const
{
    QVector<HandleInfo> handles;
    for (int i = 0; i < m_entries.size(); ++i) {
        const NodeInfo info = buildNodeInfo(m_entries.at(i));
        if (info.hasPrimaryPos) {
            HandleInfo handle;
            handle.nodeId = info.id;
            handle.role = HandlePrimaryPos;
            handle.normalizedPos = info.primaryPos;
            handle.movable = !info.readOnly;
            handle.readOnly = info.readOnly;
            handle.selected = info.id == selectedNodeId;
            handle.label = info.rootNode ? QStringLiteral("look") : info.displayName;
            handles.push_back(handle);
        }
        if (info.hasSecondaryPos) {
            HandleInfo handle;
            handle.nodeId = info.id;
            handle.role = HandleSecondaryPos;
            handle.normalizedPos = info.secondaryPos;
            handle.movable = !info.readOnly;
            handle.readOnly = info.readOnly;
            handle.selected = info.id == selectedNodeId;
            handle.label = QStringLiteral("end");
            handles.push_back(handle);
        }
        if (info.hasSmallEyesPos) {
            HandleInfo handle;
            handle.nodeId = info.id;
            handle.role = HandleSmallEyesPos;
            handle.normalizedPos = info.smallEyesPos;
            handle.movable = !info.readOnly;
            handle.readOnly = info.readOnly;
            handle.selected = info.id == selectedNodeId;
            handle.label = QStringLiteral("smallEyes");
            handles.push_back(handle);
        }
        if (info.supportsClickMultiSteps) {
            for (int stepIdx = 0; stepIdx < info.clickSteps.size(); ++stepIdx) {
                HandleInfo handle;
                handle.nodeId = info.id;
                handle.role = HandleMultiStepPos;
                handle.stepIndex = stepIdx;
                handle.normalizedPos = info.clickSteps.at(stepIdx).pos;
                handle.movable = !info.readOnly;
                handle.readOnly = info.readOnly;
                handle.selected = info.id == selectedNodeId;
                handle.label = stepIdx == 0
                    ? QStringLiteral("%1 #1").arg(info.displayName)
                    : QStringLiteral("#%1").arg(stepIdx + 1);
                handles.push_back(handle);
            }
        }
    }
    return handles;
}

KeymapEditorDocument::NodeInfo KeymapEditorDocument::nodeInfo(int nodeId) const
{
    const NodeEntry *entry = findEntry(nodeId);
    return entry ? buildNodeInfo(*entry) : NodeInfo();
}

int KeymapEditorDocument::createNode(NodeType type, const QPointF &anchorNormalized)
{
    if (type == NodeUnknown) {
        return -1;
    }

    const QPointF anchor = clampNormalized(anchorNormalized);
    NodeEntry entry;
    entry.id = m_nextNodeId++;
    entry.type = type;
    entry.readOnly = false;

    switch (type) {
    case NodeMouseMove:
        for (int i = 0; i < m_entries.size(); ++i) {
            if (m_entries.at(i).rootNode) {
                return m_entries.at(i).id;
            }
        }
        entry.rootNode = true;
        entry.object.insert(QStringLiteral("type"), QStringLiteral("KMT_MOUSE_MOVE"));
        entry.object.insert(QStringLiteral("speedRatioX"), 3.0);
        entry.object.insert(QStringLiteral("speedRatioY"), 2.0);
        entry.object.insert(QStringLiteral("startPos"), makePosObject(anchor));
        m_entries.prepend(entry);
        break;
    case NodeClick:
        entry.object.insert(QStringLiteral("type"), QStringLiteral("KMT_CLICK"));
        entry.object.insert(QStringLiteral("key"), QStringLiteral("Key_F1"));
        entry.object.insert(QStringLiteral("pos"), makePosObject(anchor));
        entry.object.insert(QStringLiteral("switchMap"), false);
        m_entries.push_back(entry);
        break;
    case NodeClickTwice:
        entry.object.insert(QStringLiteral("type"), QStringLiteral("KMT_CLICK_TWICE"));
        entry.object.insert(QStringLiteral("key"), QStringLiteral("Key_F4"));
        entry.object.insert(QStringLiteral("pos"), makePosObject(anchor));
        m_entries.push_back(entry);
        break;
    case NodeClickMulti: {
        entry.object.insert(QStringLiteral("type"), QStringLiteral("KMT_CLICK_MULTI"));
        entry.object.insert(QStringLiteral("key"), QStringLiteral("Key_F5"));
        QJsonArray clickNodes;
        QJsonObject step1;
        step1.insert(QStringLiteral("delay"), 0);
        step1.insert(QStringLiteral("pos"), makePosObject(anchor));
        QJsonObject step2;
        step2.insert(QStringLiteral("delay"), 100);
        step2.insert(QStringLiteral("pos"), makePosObject(clampNormalized(anchor + QPointF(0.06, 0.0))));
        clickNodes.push_back(step1);
        clickNodes.push_back(step2);
        entry.object.insert(QStringLiteral("clickNodes"), clickNodes);
        m_entries.push_back(entry);
        break;
    }
    case NodeSteerWheel:
        entry.object.insert(QStringLiteral("type"), QStringLiteral("KMT_STEER_WHEEL"));
        entry.object.insert(QStringLiteral("centerPos"), makePosObject(anchor));
        entry.object.insert(QStringLiteral("leftKey"), QStringLiteral("Key_A"));
        entry.object.insert(QStringLiteral("rightKey"), QStringLiteral("Key_D"));
        entry.object.insert(QStringLiteral("upKey"), QStringLiteral("Key_W"));
        entry.object.insert(QStringLiteral("downKey"), QStringLiteral("Key_S"));
        entry.object.insert(QStringLiteral("leftOffset"), 0.1);
        entry.object.insert(QStringLiteral("rightOffset"), 0.1);
        entry.object.insert(QStringLiteral("upOffset"), 0.1);
        entry.object.insert(QStringLiteral("downOffset"), 0.1);
        m_entries.push_back(entry);
        break;
    case NodeDrag:
        entry.object.insert(QStringLiteral("type"), QStringLiteral("KMT_DRAG"));
        entry.object.insert(QStringLiteral("key"), QStringLiteral("Key_F2"));
        entry.object.insert(QStringLiteral("startPos"), makePosObject(anchor));
        entry.object.insert(QStringLiteral("endPos"), makePosObject(clampNormalized(anchor + QPointF(0.08, 0.0))));
        entry.object.insert(QStringLiteral("startDelay"), 0);
        entry.object.insert(QStringLiteral("dragSpeed"), 1.0);
        m_entries.push_back(entry);
        break;
    case NodeAndroidKey:
        entry.object.insert(QStringLiteral("type"), QStringLiteral("KMT_ANDROID_KEY"));
        entry.object.insert(QStringLiteral("key"), QStringLiteral("Key_F3"));
        entry.object.insert(QStringLiteral("androidKey"), static_cast<int>(AKEYCODE_BACK));
        m_entries.push_back(entry);
        break;
    default:
        return -1;
    }

    setDirty(true);
    emit nodeListChanged();
    emit nodeChanged(entry.id);
    return entry.id;
}

bool KeymapEditorDocument::deleteNode(int nodeId)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).id != nodeId) {
            continue;
        }
        m_entries.remove(i);
        setDirty(true);
        emit nodeListChanged();
        return true;
    }
    return false;
}

bool KeymapEditorDocument::setSwitchKey(const QString &jsonKey)
{
    if (!hasLoadedDocument()) {
        return false;
    }

    KeyMap::ActionType type = KeyMap::AT_INVALID;
    int value = 0;
    if (!KeymapKeyCodec::decodeJsonKey(jsonKey, type, value)) {
        return false;
    }
    Q_UNUSED(type)
    Q_UNUSED(value)

    if (m_rootObject.value(QStringLiteral("switchKey")).toString() == jsonKey) {
        return true;
    }

    m_rootObject.insert(QStringLiteral("switchKey"), jsonKey);
    setDirty(true);
    emit switchKeyChanged(jsonKey);
    return true;
}

bool KeymapEditorDocument::setComment(int nodeId, const QString &comment)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly) {
        return false;
    }
    if (comment.trimmed().isEmpty()) {
        entry->object.remove(QStringLiteral("comment"));
    } else {
        entry->object.insert(QStringLiteral("comment"), comment);
    }
    emitNodeChanged(entry);
    emit nodeListChanged();
    return true;
}

bool KeymapEditorDocument::setAlwaysActive(int nodeId, bool enabled)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly) {
        return false;
    }
    if (enabled) {
        entry->object.insert(QStringLiteral("alwaysActive"), true);
    } else {
        entry->object.remove(QStringLiteral("alwaysActive"));
    }
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setSwitchMap(int nodeId, bool enabled)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClick) {
        return false;
    }
    entry->object.insert(QStringLiteral("switchMap"), enabled);
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setReanchorSteerWheel(int nodeId, bool enabled)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClick) {
        return false;
    }
    if (enabled) {
        entry->object.insert(QStringLiteral("reanchorSteerWheel"), true);
        const bool hasTriggerUp = entry->object.contains(QStringLiteral("reanchorReleaseOnTriggerUp"))
            && entry->object.value(QStringLiteral("reanchorReleaseOnTriggerUp")).isBool();
        const bool hasSteerUp = entry->object.contains(QStringLiteral("reanchorReleaseOnSteerUp"))
            && entry->object.value(QStringLiteral("reanchorReleaseOnSteerUp")).isBool();
        if (!hasTriggerUp && !hasSteerUp) {
            entry->object.insert(QStringLiteral("reanchorReleaseOnTriggerUp"), true);
            entry->object.insert(QStringLiteral("reanchorReleaseOnSteerUp"), false);
        }
    } else {
        entry->object.remove(QStringLiteral("reanchorSteerWheel"));
        entry->object.remove(QStringLiteral("reanchorReleaseOnTriggerUp"));
        entry->object.remove(QStringLiteral("reanchorReleaseOnSteerUp"));
        entry->object.remove(QStringLiteral("reanchorDelayMs"));
    }
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setReanchorReleaseConditions(int nodeId, bool releaseOnTriggerUp, bool releaseOnSteerUp)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClick) {
        return false;
    }
    entry->object.insert(QStringLiteral("reanchorReleaseOnTriggerUp"), releaseOnTriggerUp);
    entry->object.insert(QStringLiteral("reanchorReleaseOnSteerUp"), releaseOnSteerUp);
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setReanchorDelayMs(int nodeId, int delayMs)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClick) {
        return false;
    }
    const int clamped = qBound(0, delayMs, 5000);
    entry->object.insert(QStringLiteral("reanchorDelayMs"), clamped);
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setSteerWheelDirectMode(int nodeId, bool enabled)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeSteerWheel) {
        return false;
    }
    if (enabled) {
        entry->object.insert(QStringLiteral("directMode"), true);
    } else {
        entry->object.remove(QStringLiteral("directMode"));
    }
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setAndroidKey(int nodeId, int androidKey)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly) {
        return false;
    }
    if (entry->type != NodeAndroidKey && entry->type != NodeClick && entry->type != NodeClickTwice) {
        return false;
    }

    const int clamped = qBound(0, androidKey, 500);
    if (entry->type != NodeAndroidKey && clamped == 0) {
        entry->object.remove(QStringLiteral("androidKey"));
    } else {
        entry->object.insert(QStringLiteral("androidKey"), clamped);
    }
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setKeyBinding(int nodeId, KeyBindingField field, const QString &jsonKey)
{
    if (field == BindingSwitchKey) {
        return setSwitchKey(jsonKey);
    }

    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly) {
        return false;
    }

    KeyMap::ActionType type = KeyMap::AT_INVALID;
    int value = 0;
    if (!KeymapKeyCodec::decodeJsonKey(jsonKey, type, value)) {
        return false;
    }
    Q_UNUSED(type)
    Q_UNUSED(value)

    switch (field) {
    case BindingPrimary:
        if (entry->type == NodeMouseMove || entry->type == NodeSteerWheel) {
            return false;
        }
        entry->object.insert(QStringLiteral("key"), jsonKey);
        break;
    case BindingSteerLeft:
        if (entry->type != NodeSteerWheel) {
            return false;
        }
        entry->object.insert(QStringLiteral("leftKey"), jsonKey);
        break;
    case BindingSteerRight:
        if (entry->type != NodeSteerWheel) {
            return false;
        }
        entry->object.insert(QStringLiteral("rightKey"), jsonKey);
        break;
    case BindingSteerUp:
        if (entry->type != NodeSteerWheel) {
            return false;
        }
        entry->object.insert(QStringLiteral("upKey"), jsonKey);
        break;
    case BindingSteerDown:
        if (entry->type != NodeSteerWheel) {
            return false;
        }
        entry->object.insert(QStringLiteral("downKey"), jsonKey);
        break;
    case BindingSmallEyes: {
        if (entry->type != NodeMouseMove) {
            return false;
        }
        QJsonObject smallEyes = entry->object.value(QStringLiteral("smallEyes")).toObject();
        if (smallEyes.isEmpty()) {
            smallEyes = buildDefaultSmallEyesObject(QPointF(kDefaultSmallEyesX, kDefaultSmallEyesY));
        }
        smallEyes.insert(QStringLiteral("type"), QStringLiteral("KMT_CLICK"));
        smallEyes.insert(QStringLiteral("switchMap"), false);
        if (!smallEyes.contains(QStringLiteral("pos")) || !smallEyes.value(QStringLiteral("pos")).isObject()) {
            smallEyes.insert(QStringLiteral("pos"), makePosObject(QPointF(kDefaultSmallEyesX, kDefaultSmallEyesY)));
        }
        smallEyes.insert(QStringLiteral("key"), jsonKey);
        entry->object.insert(QStringLiteral("smallEyes"), smallEyes);
        break;
    }
    default:
        return false;
    }

    emitNodeChanged(entry);
    emit nodeListChanged();
    return true;
}

bool KeymapEditorDocument::setHandlePosition(int nodeId, HandleRole role, const QPointF &normalizedPos, int stepIndex)
{
    if (role == HandleMultiStepPos) {
        return setClickMultiStepPos(nodeId, stepIndex, normalizedPos);
    }

    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly) {
        return false;
    }

    const QPointF clamped = clampNormalized(normalizedPos);
    switch (entry->type) {
    case NodeMouseMove:
        if (role == HandlePrimaryPos) {
            entry->object.insert(QStringLiteral("startPos"), makePosObject(clamped));
        } else if (role == HandleSmallEyesPos) {
            QJsonObject smallEyes = entry->object.value(QStringLiteral("smallEyes")).toObject();
            if (smallEyes.isEmpty()) {
                return false;
            }
            smallEyes.insert(QStringLiteral("type"), QStringLiteral("KMT_CLICK"));
            if (!smallEyes.contains(QStringLiteral("switchMap"))) {
                smallEyes.insert(QStringLiteral("switchMap"), false);
            }
            smallEyes.insert(QStringLiteral("pos"), makePosObject(clamped));
            entry->object.insert(QStringLiteral("smallEyes"), smallEyes);
        } else {
            return false;
        }
        break;
    case NodeClick:
    case NodeClickTwice:
        if (role != HandlePrimaryPos) {
            return false;
        }
        entry->object.insert(QStringLiteral("pos"), makePosObject(clamped));
        break;
    case NodeDrag:
        if (role == HandlePrimaryPos) {
            entry->object.insert(QStringLiteral("startPos"), makePosObject(clamped));
        } else if (role == HandleSecondaryPos) {
            entry->object.insert(QStringLiteral("endPos"), makePosObject(clamped));
        } else {
            return false;
        }
        break;
    case NodeSteerWheel:
        if (role != HandlePrimaryPos) {
            return false;
        }
        entry->object.insert(QStringLiteral("centerPos"), makePosObject(clamped));
        break;
    default:
        return false;
    }

    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setMouseMoveSpeed(int nodeId, double speedRatioX, double speedRatioY)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeMouseMove) {
        return false;
    }

    const double clampedX = roundDecimal(qBound(0.001, speedRatioX, 100.0));
    const double clampedY = roundDecimal(qBound(0.001, speedRatioY, 100.0));
    entry->object.remove(QStringLiteral("speedRatio"));
    entry->object.insert(QStringLiteral("speedRatioX"), clampedX);
    entry->object.insert(QStringLiteral("speedRatioY"), clampedY);
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setSmallEyesEnabled(int nodeId, bool enabled)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeMouseMove) {
        return false;
    }

    if (enabled) {
        QJsonObject smallEyes = entry->object.value(QStringLiteral("smallEyes")).toObject();
        if (smallEyes.isEmpty()) {
            smallEyes = buildDefaultSmallEyesObject(QPointF(kDefaultSmallEyesX, kDefaultSmallEyesY));
        } else {
            smallEyes.insert(QStringLiteral("type"), QStringLiteral("KMT_CLICK"));
            if (!smallEyes.contains(QStringLiteral("switchMap"))) {
                smallEyes.insert(QStringLiteral("switchMap"), false);
            }
            if (smallEyes.value(QStringLiteral("key")).toString().trimmed().isEmpty()) {
                smallEyes.insert(QStringLiteral("key"), QStringLiteral("Key_Alt"));
            }
            if (!smallEyes.contains(QStringLiteral("pos")) || !smallEyes.value(QStringLiteral("pos")).isObject()) {
                smallEyes.insert(QStringLiteral("pos"), makePosObject(QPointF(kDefaultSmallEyesX, kDefaultSmallEyesY)));
            }
        }
        entry->object.insert(QStringLiteral("smallEyes"), smallEyes);
    } else {
        entry->object.remove(QStringLiteral("smallEyes"));
    }

    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setSteerWheelOffsets(int nodeId, double leftOffset, double rightOffset, double upOffset, double downOffset)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeSteerWheel) {
        return false;
    }

    entry->object.insert(QStringLiteral("leftOffset"), roundDecimal(qBound(0.001, leftOffset, 1.0)));
    entry->object.insert(QStringLiteral("rightOffset"), roundDecimal(qBound(0.001, rightOffset, 1.0)));
    entry->object.insert(QStringLiteral("upOffset"), roundDecimal(qBound(0.001, upOffset, 1.0)));
    entry->object.insert(QStringLiteral("downOffset"), roundDecimal(qBound(0.001, downOffset, 1.0)));
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setDragParams(int nodeId, int startDelayMs, double dragSpeed)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeDrag) {
        return false;
    }

    entry->object.insert(QStringLiteral("startDelay"), qMax(0, startDelayMs));
    entry->object.insert(QStringLiteral("dragSpeed"), roundDecimal(qBound(0.0, dragSpeed, 1.0)));
    emitNodeChanged(entry);
    return true;
}

int KeymapEditorDocument::addClickMultiStep(int nodeId, int delayMs, const QPointF &normalizedPos)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClickMulti) {
        return -1;
    }

    QJsonArray clickNodes = entry->object.value(QStringLiteral("clickNodes")).toArray();
    if (clickNodes.size() >= MAX_DELAY_CLICK_NODES) {
        return -1;
    }

    QJsonObject step;
    step.insert(QStringLiteral("delay"), qMax(0, delayMs));
    step.insert(QStringLiteral("pos"), makePosObject(normalizedPos));
    const int insertedIndex = clickNodes.size();
    clickNodes.push_back(step);
    entry->object.insert(QStringLiteral("clickNodes"), clickNodes);
    emitNodeChanged(entry);
    return insertedIndex;
}

bool KeymapEditorDocument::removeClickMultiStep(int nodeId, int stepIndex)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClickMulti) {
        return false;
    }

    QJsonArray clickNodes = entry->object.value(QStringLiteral("clickNodes")).toArray();
    if (clickNodes.size() <= 1 || stepIndex < 0 || stepIndex >= clickNodes.size()) {
        return false;
    }

    clickNodes.removeAt(stepIndex);
    entry->object.insert(QStringLiteral("clickNodes"), clickNodes);
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::moveClickMultiStep(int nodeId, int fromIndex, int toIndex)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClickMulti) {
        return false;
    }

    QJsonArray clickNodes = entry->object.value(QStringLiteral("clickNodes")).toArray();
    if (fromIndex < 0 || fromIndex >= clickNodes.size()
        || toIndex < 0 || toIndex >= clickNodes.size()
        || fromIndex == toIndex) {
        return false;
    }

    const QJsonValue moved = clickNodes.at(fromIndex);
    clickNodes.removeAt(fromIndex);
    clickNodes.insert(toIndex, moved);
    entry->object.insert(QStringLiteral("clickNodes"), clickNodes);
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setClickMultiStepDelay(int nodeId, int stepIndex, int delayMs)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClickMulti) {
        return false;
    }

    QJsonArray clickNodes = entry->object.value(QStringLiteral("clickNodes")).toArray();
    if (stepIndex < 0 || stepIndex >= clickNodes.size()) {
        return false;
    }

    QJsonObject step = clickNodes.at(stepIndex).toObject();
    step.insert(QStringLiteral("delay"), qMax(0, delayMs));
    clickNodes.replace(stepIndex, step);
    entry->object.insert(QStringLiteral("clickNodes"), clickNodes);
    emitNodeChanged(entry);
    return true;
}

bool KeymapEditorDocument::setClickMultiStepPos(int nodeId, int stepIndex, const QPointF &normalizedPos)
{
    NodeEntry *entry = findEntry(nodeId);
    if (!entry || entry->readOnly || entry->type != NodeClickMulti) {
        return false;
    }

    QJsonArray clickNodes = entry->object.value(QStringLiteral("clickNodes")).toArray();
    if (stepIndex < 0 || stepIndex >= clickNodes.size()) {
        return false;
    }

    QJsonObject step = clickNodes.at(stepIndex).toObject();
    step.insert(QStringLiteral("pos"), makePosObject(normalizedPos));
    clickNodes.replace(stepIndex, step);
    entry->object.insert(QStringLiteral("clickNodes"), clickNodes);
    emitNodeChanged(entry);
    return true;
}

void KeymapEditorDocument::clear()
{
    m_rootObject = QJsonObject();
    m_entries.clear();
    m_filePath.clear();
    m_displayName.clear();
    m_dirty = false;
    m_nextNodeId = 1;
}

void KeymapEditorDocument::setDirty(bool dirty)
{
    if (m_dirty == dirty) {
        return;
    }
    m_dirty = dirty;
    emit dirtyChanged(m_dirty);
}

QPointF KeymapEditorDocument::clampNormalized(const QPointF &point)
{
    return QPointF(qBound(0.0, point.x(), 1.0), qBound(0.0, point.y(), 1.0));
}

QJsonObject KeymapEditorDocument::makePosObject(const QPointF &point)
{
    const QPointF clamped = clampNormalized(point);
    QJsonObject pos;
    pos.insert(QStringLiteral("x"), roundNormalizedComponent(clamped.x()));
    pos.insert(QStringLiteral("y"), roundNormalizedComponent(clamped.y()));
    return pos;
}

QString KeymapEditorDocument::nodeTypeName(NodeType type)
{
    switch (type) {
    case NodeMouseMove:
        return QStringLiteral("KMT_MOUSE_MOVE");
    case NodeClick:
        return QStringLiteral("KMT_CLICK");
    case NodeClickTwice:
        return QStringLiteral("KMT_CLICK_TWICE");
    case NodeClickMulti:
        return QStringLiteral("KMT_CLICK_MULTI");
    case NodeSteerWheel:
        return QStringLiteral("KMT_STEER_WHEEL");
    case NodeDrag:
        return QStringLiteral("KMT_DRAG");
    case NodeAndroidKey:
        return QStringLiteral("KMT_ANDROID_KEY");
    default:
        return QStringLiteral("UNKNOWN");
    }
}

QString KeymapEditorDocument::nodeDisplayName(const NodeEntry &entry)
{
    const QString comment = entry.object.value(QStringLiteral("comment")).toString().trimmed();
    if (!comment.isEmpty()) {
        return comment;
    }

    if (entry.rootNode) {
        return QStringLiteral("Mouse Look");
    }

    const QString key = primaryJsonKeyForNode(entry.object);
    if (!key.isEmpty()) {
        return KeymapKeyCodec::displayStringForJsonKey(key);
    }

    return nodeTypeName(entry.type);
}

KeymapEditorDocument::NodeType KeymapEditorDocument::parseNodeType(const QJsonObject &object)
{
    const QString type = object.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("KMT_MOUSE_MOVE")) {
        return NodeMouseMove;
    }
    if (type == QStringLiteral("KMT_CLICK")) {
        return NodeClick;
    }
    if (type == QStringLiteral("KMT_CLICK_TWICE")) {
        return NodeClickTwice;
    }
    if (type == QStringLiteral("KMT_CLICK_MULTI")) {
        return NodeClickMulti;
    }
    if (type == QStringLiteral("KMT_STEER_WHEEL")) {
        return NodeSteerWheel;
    }
    if (type == QStringLiteral("KMT_DRAG")) {
        return NodeDrag;
    }
    if (type == QStringLiteral("KMT_ANDROID_KEY")) {
        return NodeAndroidKey;
    }
    return NodeUnknown;
}

bool KeymapEditorDocument::supportsEditing(NodeType type)
{
    switch (type) {
    case NodeMouseMove:
    case NodeClick:
    case NodeClickTwice:
    case NodeClickMulti:
    case NodeSteerWheel:
    case NodeDrag:
    case NodeAndroidKey:
        return true;
    default:
        return false;
    }
}

bool KeymapEditorDocument::supportsOverlayHandle(NodeType type)
{
    switch (type) {
    case NodeMouseMove:
    case NodeClick:
    case NodeClickTwice:
    case NodeClickMulti:
    case NodeDrag:
    case NodeSteerWheel:
        return true;
    default:
        return false;
    }
}

KeymapEditorDocument::NodeEntry *KeymapEditorDocument::findEntry(int nodeId)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].id == nodeId) {
            return &m_entries[i];
        }
    }
    return nullptr;
}

const KeymapEditorDocument::NodeEntry *KeymapEditorDocument::findEntry(int nodeId) const
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).id == nodeId) {
            return &m_entries.at(i);
        }
    }
    return nullptr;
}

KeymapEditorDocument::NodeInfo KeymapEditorDocument::buildNodeInfo(const NodeEntry &entry) const
{
    NodeInfo info;
    info.id = entry.id;
    info.type = entry.type;
    info.typeName = nodeTypeName(entry.type);
    info.displayName = nodeDisplayName(entry);
    info.comment = entry.object.value(QStringLiteral("comment")).toString();
    info.readOnly = entry.readOnly;
    info.rootNode = entry.rootNode;
    info.canDelete = !entry.readOnly;

    switch (entry.type) {
    case NodeMouseMove: {
        info.supportsComment = true;
        info.supportsMouseMoveParams = true;
        info.hasPrimaryPos = true;
        info.primaryPos = clampNormalized(readPosObject(entry.object, QStringLiteral("startPos")));

        double ratioX = 3.0;
        double ratioY = 2.0;
        if (entry.object.contains(QStringLiteral("speedRatio")) && entry.object.value(QStringLiteral("speedRatio")).isDouble()) {
            const double legacyRatio = entry.object.value(QStringLiteral("speedRatio")).toDouble(3.0);
            ratioX = legacyRatio;
            ratioY = qMax(0.001, legacyRatio / 2.25);
        }
        if (entry.object.contains(QStringLiteral("speedRatioX")) && entry.object.value(QStringLiteral("speedRatioX")).isDouble()) {
            ratioX = entry.object.value(QStringLiteral("speedRatioX")).toDouble(ratioX);
        }
        if (entry.object.contains(QStringLiteral("speedRatioY")) && entry.object.value(QStringLiteral("speedRatioY")).isDouble()) {
            ratioY = entry.object.value(QStringLiteral("speedRatioY")).toDouble(ratioY);
        }
        info.speedRatioX = qBound(0.001, ratioX, 100.0);
        info.speedRatioY = qBound(0.001, ratioY, 100.0);

        if (entry.object.contains(QStringLiteral("smallEyes")) && entry.object.value(QStringLiteral("smallEyes")).isObject()) {
            const QJsonObject smallEyes = entry.object.value(QStringLiteral("smallEyes")).toObject();
            info.smallEyesEnabled = true;
            info.smallEyesKey = smallEyes.value(QStringLiteral("key")).toString();
            info.hasSmallEyesPos = true;
            info.smallEyesPos = clampNormalized(
                readPosObject(smallEyes, QStringLiteral("pos"), QPointF(kDefaultSmallEyesX, kDefaultSmallEyesY)));
        }
        break;
    }
    case NodeClick:
    case NodeClickTwice:
        info.supportsComment = true;
        info.supportsAlwaysActive = true;
        info.supportsPrimaryKey = true;
        info.supportsSwitchMap = entry.type == NodeClick;
        info.supportsReanchorSteerWheel = entry.type == NodeClick;
        info.supportsAndroidKey = true;
        info.primaryKey = primaryJsonKeyForNode(entry.object);
        info.alwaysActive = entry.object.value(QStringLiteral("alwaysActive")).toBool(false);
        info.switchMap = entry.object.value(QStringLiteral("switchMap")).toBool(false);
        info.reanchorSteerWheel = (entry.type == NodeClick)
            && entry.object.value(QStringLiteral("reanchorSteerWheel")).toBool(false);
        if (entry.type == NodeClick) {
            const bool hasTriggerUp = entry.object.contains(QStringLiteral("reanchorReleaseOnTriggerUp"))
                && entry.object.value(QStringLiteral("reanchorReleaseOnTriggerUp")).isBool();
            const bool hasSteerUp = entry.object.contains(QStringLiteral("reanchorReleaseOnSteerUp"))
                && entry.object.value(QStringLiteral("reanchorReleaseOnSteerUp")).isBool();
            if (hasTriggerUp || hasSteerUp) {
                info.reanchorReleaseOnTriggerUp = hasTriggerUp
                    ? entry.object.value(QStringLiteral("reanchorReleaseOnTriggerUp")).toBool()
                    : false;
                info.reanchorReleaseOnSteerUp = hasSteerUp
                    ? entry.object.value(QStringLiteral("reanchorReleaseOnSteerUp")).toBool()
                    : false;
            } else {
                info.reanchorReleaseOnTriggerUp = true;
                info.reanchorReleaseOnSteerUp = false;
            }
            info.reanchorDelayMs = qBound(0, entry.object.value(QStringLiteral("reanchorDelayMs")).toInt(0), 5000);
        }
        info.androidKey = qBound(0, entry.object.value(QStringLiteral("androidKey")).toInt(AKEYCODE_UNKNOWN), 500);
        if (entry.object.contains(QStringLiteral("pos")) && entry.object.value(QStringLiteral("pos")).isObject()) {
            info.hasPrimaryPos = true;
            info.primaryPos = clampNormalized(readPosObject(entry.object, QStringLiteral("pos")));
        }
        break;
    case NodeClickMulti: {
        info.supportsComment = true;
        info.supportsAlwaysActive = true;
        info.supportsPrimaryKey = true;
        info.supportsClickMultiSteps = true;
        info.primaryKey = primaryJsonKeyForNode(entry.object);
        info.alwaysActive = entry.object.value(QStringLiteral("alwaysActive")).toBool(false);
        const QJsonArray clickNodes = entry.object.value(QStringLiteral("clickNodes")).toArray();
        info.clickSteps.reserve(clickNodes.size());
        for (int i = 0; i < clickNodes.size() && i < MAX_DELAY_CLICK_NODES; ++i) {
            if (!clickNodes.at(i).isObject()) {
                continue;
            }
            const QJsonObject stepObj = clickNodes.at(i).toObject();
            DelayClickStep step;
            step.delay = qMax(0, stepObj.value(QStringLiteral("delay")).toInt(0));
            step.pos = clampNormalized(readPosObject(stepObj, QStringLiteral("pos")));
            info.clickSteps.push_back(step);
        }
        break;
    }
    case NodeSteerWheel:
        info.supportsComment = true;
        info.supportsAlwaysActive = true;
        info.supportsDirectionalKeys = true;
        info.supportsSteerOffsets = true;
        info.supportsSteerDirectMode = true;
        info.alwaysActive = entry.object.value(QStringLiteral("alwaysActive")).toBool(false);
        info.steerDirectMode = entry.object.value(QStringLiteral("directMode")).toBool(false);
        info.leftKey = entry.object.value(QStringLiteral("leftKey")).toString();
        info.rightKey = entry.object.value(QStringLiteral("rightKey")).toString();
        info.upKey = entry.object.value(QStringLiteral("upKey")).toString();
        info.downKey = entry.object.value(QStringLiteral("downKey")).toString();
        info.leftOffset = qBound(0.001, entry.object.value(QStringLiteral("leftOffset")).toDouble(0.1), 1.0);
        info.rightOffset = qBound(0.001, entry.object.value(QStringLiteral("rightOffset")).toDouble(0.1), 1.0);
        info.upOffset = qBound(0.001, entry.object.value(QStringLiteral("upOffset")).toDouble(0.1), 1.0);
        info.downOffset = qBound(0.001, entry.object.value(QStringLiteral("downOffset")).toDouble(0.1), 1.0);
        if (entry.object.contains(QStringLiteral("centerPos")) && entry.object.value(QStringLiteral("centerPos")).isObject()) {
            info.hasPrimaryPos = true;
            info.primaryPos = clampNormalized(readPosObject(entry.object, QStringLiteral("centerPos")));
        }
        break;
    case NodeDrag:
        info.supportsComment = true;
        info.supportsAlwaysActive = true;
        info.supportsPrimaryKey = true;
        info.supportsDragParams = true;
        info.primaryKey = primaryJsonKeyForNode(entry.object);
        info.alwaysActive = entry.object.value(QStringLiteral("alwaysActive")).toBool(false);
        info.startDelay = qMax(0, entry.object.value(QStringLiteral("startDelay")).toInt(0));
        info.dragSpeed = qBound(0.0, entry.object.value(QStringLiteral("dragSpeed")).toDouble(1.0), 1.0);
        if (entry.object.contains(QStringLiteral("startPos")) && entry.object.value(QStringLiteral("startPos")).isObject()) {
            info.hasPrimaryPos = true;
            info.primaryPos = clampNormalized(readPosObject(entry.object, QStringLiteral("startPos")));
        }
        if (entry.object.contains(QStringLiteral("endPos")) && entry.object.value(QStringLiteral("endPos")).isObject()) {
            info.hasSecondaryPos = true;
            info.secondaryPos = clampNormalized(readPosObject(entry.object, QStringLiteral("endPos")));
        }
        break;
    case NodeAndroidKey:
        info.supportsComment = true;
        info.supportsAlwaysActive = true;
        info.supportsPrimaryKey = true;
        info.supportsAndroidKey = true;
        info.primaryKey = primaryJsonKeyForNode(entry.object);
        info.alwaysActive = entry.object.value(QStringLiteral("alwaysActive")).toBool(false);
        info.androidKey = qBound(0, entry.object.value(QStringLiteral("androidKey")).toInt(AKEYCODE_UNKNOWN), 500);
        break;
    default:
        break;
    }

    return info;
}

void KeymapEditorDocument::emitNodeChanged(NodeEntry *entry)
{
    if (!entry) {
        return;
    }
    setDirty(true);
    emit nodeChanged(entry->id);
}
