#include "saveslot.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace {

const QString kFormat = QStringLiteral("pig4-timeline");
constexpr int kVersion = 1;
const QString kSlotsDir = QStringLiteral("slots");
const QString kThumbDir = QStringLiteral("thumbs");
constexpr int kThumbQuality = 80;

QString nowIso()
{
    return QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
}

void setError(QString *errorMessage, const QString &text)
{
    if (errorMessage != nullptr)
        *errorMessage = text;
}

bool validSlotId(const QString &slotId)
{
    if (slotId.isEmpty())
        return false;
    for (const QChar ch : slotId) {
        if (!ch.isLetterOrNumber() && ch != QLatin1Char('-')
            && ch != QLatin1Char('_')) {
            return false;
        }
    }
    return true;
}

QString nodeThumbName(const QString &slotId, int nodeId, const QString &ext)
{
    Q_UNUSED(slotId);
    return kThumbDir + QLatin1Char('/') + QString::number(nodeId)
         + QLatin1Char('.') + ext;
}

} // namespace

QString SaveSlotStore::savesRoot()
{
    const QString overrideDir = qEnvironmentVariable("PIG4_SAVE_DIR");
    if (!overrideDir.isEmpty()) {
        const QDir dir(overrideDir);
        if (!dir.absolutePath().isEmpty())
            return QDir::cleanPath(dir.absolutePath());
    }

#ifdef Q_OS_ANDROID
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/saves");
#elif defined(Q_OS_MACOS)
    // 绿色模式：saves 放在 .app 同级，而不是只读的 bundle 内部。
    const QString appDir = QDir::cleanPath(QCoreApplication::applicationDirPath());
    if (appDir.endsWith(QStringLiteral("/Contents/MacOS"))) {
        return QDir::cleanPath(appDir + QStringLiteral("/../../../saves"));
    }
#endif

    return QDir::cleanPath(QCoreApplication::applicationDirPath()
                           + QStringLiteral("/saves"));
}

bool SaveSlotStore::hasEnding(const QString &id)
{
    QSettings endings(savesRoot() + "/endings.ini", QSettings::IniFormat);
    return endings.value(id, false).toBool();
}

EndingResult EndingResult::calculate(int minutes, int seconds, bool loaded)
{
    // 原作 Game.showScore。3D 版无地图自动移动，旧存档没有完整计时。
    if (minutes == 0 || seconds < 0)
        return {true};
    const int bonus = minutes * 2;
    const int base = 1000 + bonus;
    const int top = base - bonus * 3 / 10;
    int score = std::max(100, base - seconds / 30 - (seconds % 30 != 0));
    QString grade;
    if (score < 400) grade = "D";
    else if (score < 700) grade = "C";
    else if (score < 900) grade = "B";
    else if (score < 1000) grade = "A";
    else if (score < base - bonus * 6 / 10) grade = "S";
    else if (score < top) grade = "SS";
    else if (loaded) {
        score = top;
        grade = "SS";
    } else {
        grade = "SSS";
    }
    return {true, seconds, score, grade};
}

EndingResult SaveSlotStore::endingResult(const QString &id)
{
    QSettings endings(savesRoot() + "/endings.ini", QSettings::IniFormat);
    if (!endings.value(id, false).toBool())
        return {};
    endings.beginGroup("best/" + id);
    return {true, endings.value("seconds", -1).toInt(),
            endings.value("score", 0).toInt(), endings.value("grade").toString()};
}

bool SaveSlotStore::recordEnding(const QString &id, const EndingResult &result)
{
    QSettings endings(savesRoot() + "/endings.ini", QSettings::IniFormat);
    endings.setValue(id, true);
    endings.beginGroup("best/" + id);
    const int previous = endings.value("score", 0).toInt();
    if (result.score > previous || (result.score == previous && result.score > 0
            && result.seconds < endings.value("seconds").toInt())) {
        endings.setValue("score", result.score);
        endings.setValue("seconds", result.seconds);
        endings.setValue("grade", result.grade);
    }
    endings.sync();
    return endings.status() == QSettings::NoError;
}

QString SaveSlotStore::slotDirectory(const QString &slotId)
{
    return QDir::cleanPath(savesRoot() + QLatin1Char('/') + kSlotsDir
                           + QLatin1Char('/') + slotId);
}

QString SaveSlotStore::slotFilePath(const QString &slotId)
{
    return QDir::cleanPath(slotDirectory(slotId) + QStringLiteral("/slot.json"));
}

bool SaveSlotStore::writeThumbnail(const QString &slotId, int nodeId,
                                   const QImage &image, QString *relativePath)
{
    if (relativePath != nullptr)
        relativePath->clear();
    if (image.isNull())
        return true;

    const QString thumbDir = QDir::cleanPath(slotDirectory(slotId)
                                             + QLatin1Char('/') + kThumbDir);
    if (!QDir().mkpath(thumbDir)) {
        qWarning() << "save slot: cannot create thumbnail dir" << thumbDir;
        return false;
    }

    QImageWriter writer(QDir(thumbDir).filePath(QString::number(nodeId)
                                                + QStringLiteral(".jpg")),
                        "jpg");
    writer.setQuality(kThumbQuality);
    if (writer.write(image)) {
        if (relativePath != nullptr)
            *relativePath = nodeThumbName(slotId, nodeId, QStringLiteral("jpg"));
        return true;
    }

    // JPEG 插件缺失时退回 PNG；缩略图失败不影响存档本身。
    QImageWriter pngWriter(QDir(thumbDir).filePath(QString::number(nodeId)
                                                   + QStringLiteral(".png")),
                           "png");
    if (pngWriter.write(image)) {
        if (relativePath != nullptr)
            *relativePath = nodeThumbName(slotId, nodeId, QStringLiteral("png"));
        return true;
    }

    qWarning() << "save slot: thumbnail write failed for" << slotId << nodeId;
    return false;
}

bool SaveSlotStore::readSlotFile(const QString &slotId, QJsonObject *root,
                                 QString *errorMessage) const
{
    if (root == nullptr) {
        setError(errorMessage, QStringLiteral("存档输出为空。"));
        return false;
    }
    *root = {};
    if (!validSlotId(slotId)) {
        setError(errorMessage, QStringLiteral("非法槽位 id：") + slotId);
        return false;
    }

    const QString path = slotFilePath(slotId);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(errorMessage, QStringLiteral("无法读取存档：") + path);
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        setError(errorMessage, QStringLiteral("存档格式错误：")
                                   + parseError.errorString());
        return false;
    }

    *root = doc.object();
    if (root->value(QStringLiteral("format")).toString() != kFormat) {
        setError(errorMessage, QStringLiteral("这不是 pig4 时间线存档。"));
        return false;
    }
    if (root->value(QStringLiteral("version")).toInt() > kVersion) {
        setError(errorMessage, QStringLiteral("存档版本比当前游戏新。"));
        return false;
    }
    return true;
}

bool SaveSlotStore::writeSlotFile(const QString &slotId, const QJsonObject &root,
                                  QString *errorMessage) const
{
    if (!QDir().mkpath(slotDirectory(slotId))) {
        setError(errorMessage, QStringLiteral("无法创建存档目录：")
                                   + slotDirectory(slotId));
        return false;
    }

    QSaveFile file(slotFilePath(slotId));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setError(errorMessage, QStringLiteral("无法写入存档：") + slotFilePath(slotId)
                                   + QStringLiteral("（") + file.errorString()
                                   + QStringLiteral("）"));
        return false;
    }
    const QByteArray bytes =
        QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        setError(errorMessage, QStringLiteral("写入存档失败：") + slotFilePath(slotId));
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        setError(errorMessage, QStringLiteral("提交存档失败：") + slotFilePath(slotId)
                                   + QStringLiteral("（") + file.errorString()
                                   + QStringLiteral("）"));
        return false;
    }
    return true;
}

bool SaveSlotStore::listSlots(QList<SaveSlotInfo> *outSlots,
                              QString *errorMessage) const
{
    if (outSlots == nullptr) {
        setError(errorMessage, QStringLiteral("槽位输出为空。"));
        return false;
    }
    outSlots->clear();
    if (errorMessage != nullptr)
        errorMessage->clear();

    const QDir slotsDir(QDir::cleanPath(savesRoot() + QLatin1Char('/') + kSlotsDir));
    if (!slotsDir.exists())
        return true;

    const QFileInfoList entries = slotsDir.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &entry : entries) {
        QJsonObject root;
        QString ignored;
        if (!readSlotFile(entry.fileName(), &root, &ignored))
            continue;
        const QJsonObject slot = root.value(QStringLiteral("slot")).toObject();
        SaveSlotInfo info;
        info.id = entry.fileName();
        info.createdAt = slot.value(QStringLiteral("createdAt")).toString();
        info.lastPlayedAt = slot.value(QStringLiteral("lastPlayedAt")).toString();
        info.title = slot.value(QStringLiteral("title")).toString();
        info.head = root.value(QStringLiteral("head")).toInt(-1);
        info.nodeCount = root.value(QStringLiteral("nodes")).toArray().size();
        outSlots->push_back(info);
    }

    std::sort(outSlots->begin(), outSlots->end(),
              [](const SaveSlotInfo &a, const SaveSlotInfo &b) {
        if (a.createdAt == b.createdAt)
            return a.id > b.id;
        return a.createdAt > b.createdAt;
    });
    return true;
}

bool SaveSlotStore::createSlot(const QJsonObject &state, const QString &room,
                               const QString &label, int playtimeSeconds,
                               const QImage &thumbnail, SaveSlotInfo *created,
                               QString *errorMessage,
                               const QDateTime &rootCreatedAt) const
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    const QDir slotsDir(QDir::cleanPath(savesRoot() + QLatin1Char('/') + kSlotsDir));
    if (!QDir().mkpath(slotsDir.absolutePath())) {
        setError(errorMessage, QStringLiteral("无法创建存档根目录：")
                                   + slotsDir.absolutePath());
        return false;
    }

    // 槽位 id：本地时间 + 冲突后缀，文件名只含数字/字母/连字符。
    const QString baseId =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString slotId = baseId;
    for (int suffix = 2; QDir(slotsDir.filePath(slotId)).exists(); ++suffix)
        slotId = baseId + QLatin1Char('-') + QString::number(suffix);

    const QString createdAt = (rootCreatedAt.isValid() ? rootCreatedAt
                                                       : QDateTime::currentDateTime())
                                  .toString(Qt::ISODateWithMs);
    const QString lastPlayedAt = nowIso();
    QString thumb;
    writeThumbnail(slotId, 1, thumbnail, &thumb);

    QJsonObject summary;
    summary.insert(QStringLiteral("room"), room);
    summary.insert(QStringLiteral("label"), label);

    QJsonObject node;
    node.insert(QStringLiteral("id"), 1);
    node.insert(QStringLiteral("parent"), -1);
    node.insert(QStringLiteral("kind"), QStringLiteral("root"));
    node.insert(QStringLiteral("createdAt"), createdAt);
    node.insert(QStringLiteral("playtime"), playtimeSeconds);
    node.insert(QStringLiteral("summary"), summary);
    node.insert(QStringLiteral("thumb"), thumb);
    node.insert(QStringLiteral("state"), state);

    QJsonObject slot;
    slot.insert(QStringLiteral("id"), slotId);
    slot.insert(QStringLiteral("createdAt"), createdAt);
    slot.insert(QStringLiteral("lastPlayedAt"), lastPlayedAt);
    slot.insert(QStringLiteral("title"), label.isEmpty() ? room : label);
    slot.insert(QStringLiteral("nextNodeId"), 2);

    QJsonObject root;
    root.insert(QStringLiteral("format"), kFormat);
    root.insert(QStringLiteral("version"), kVersion);
    root.insert(QStringLiteral("slot"), slot);
    root.insert(QStringLiteral("head"), 1);
    root.insert(QStringLiteral("nodes"), QJsonArray{node});

    if (!writeSlotFile(slotId, root, errorMessage))
        return false;

    if (created != nullptr) {
        SaveSlotInfo info;
        info.id = slotId;
        info.createdAt = createdAt;
        info.lastPlayedAt = lastPlayedAt;
        info.title = slot.value(QStringLiteral("title")).toString();
        info.head = 1;
        info.nodeCount = 1;
        *created = info;
    }
    return true;
}

bool SaveSlotStore::loadSlot(const QString &slotId, SlotData *data,
                             QString *errorMessage) const
{
    if (data == nullptr) {
        setError(errorMessage, QStringLiteral("槽位输出为空。"));
        return false;
    }
    *data = {};

    QJsonObject root;
    if (!readSlotFile(slotId, &root, errorMessage))
        return false;

    const QJsonObject slot = root.value(QStringLiteral("slot")).toObject();
    SaveSlotInfo info;
    info.id = slotId;
    info.createdAt = slot.value(QStringLiteral("createdAt")).toString();
    info.lastPlayedAt = slot.value(QStringLiteral("lastPlayedAt")).toString();
    info.title = slot.value(QStringLiteral("title")).toString();
    info.head = root.value(QStringLiteral("head")).toInt(-1);

    const QJsonArray nodeArray = root.value(QStringLiteral("nodes")).toArray();
    QSet<int> ids;
    for (const QJsonValue &value : nodeArray) {
        const int id = value.toObject().value(QStringLiteral("id")).toInt(-1);
        if (id <= 0 || ids.contains(id)) {
            setError(errorMessage, QStringLiteral("存档节点 id 非法或重复：")
                                       + QString::number(id));
            return false;
        }
        ids.insert(id);
    }

    for (const QJsonValue &value : nodeArray) {
        const QJsonObject object = value.toObject();
        SaveNodeInfo node;
        node.id = object.value(QStringLiteral("id")).toInt(-1);
        node.parent = object.value(QStringLiteral("parent")).toInt(-1);
        node.kind = object.value(QStringLiteral("kind")).toString();
        node.createdAt = object.value(QStringLiteral("createdAt")).toString();
        node.playtime = object.value(QStringLiteral("playtime")).toInt(0);
        const QJsonObject summary = object.value(QStringLiteral("summary")).toObject();
        node.room = summary.value(QStringLiteral("room")).toString();
        node.label = summary.value(QStringLiteral("label")).toString();
        node.thumb = object.value(QStringLiteral("thumb")).toString();
        if (node.parent != -1 && !ids.contains(node.parent)) {
            setError(errorMessage, QStringLiteral("存档节点父引用不存在：")
                                       + QString::number(node.id));
            return false;
        }
        data->nodes.push_back(node);
    }

    if (!ids.contains(info.head)) {
        setError(errorMessage, QStringLiteral("存档 head 指向不存在的节点。"));
        return false;
    }
    info.nodeCount = data->nodes.size();
    data->info = info;
    return true;
}

bool SaveSlotStore::appendNode(const QString &slotId, const QJsonObject &state,
                               const QString &kind, const QString &room,
                               const QString &label, int playtimeSeconds,
                               const QImage &thumbnail, int *nodeId,
                               QString *errorMessage) const
{
    if (kind != QStringLiteral("manual") && kind != QStringLiteral("auto")) {
        setError(errorMessage, QStringLiteral("非法节点类型：") + kind);
        return false;
    }

    QJsonObject root;
    if (!readSlotFile(slotId, &root, errorMessage))
        return false;

    QJsonArray nodes = root.value(QStringLiteral("nodes")).toArray();
    QSet<int> ids;
    int maxId = 0;
    for (const QJsonValue &value : nodes) {
        const int id = value.toObject().value(QStringLiteral("id")).toInt(-1);
        if (id > 0)
            ids.insert(id);
        maxId = std::max(maxId, id);
    }

    const int parent = root.value(QStringLiteral("head")).toInt(-1);
    if (!ids.contains(parent)) {
        setError(errorMessage, QStringLiteral("当前 head 指向不存在的节点。"));
        return false;
    }

    QJsonObject slot = root.value(QStringLiteral("slot")).toObject();
    int nextId = slot.value(QStringLiteral("nextNodeId")).toInt(1);
    nextId = std::max(nextId, maxId + 1);
    if (ids.contains(nextId))
        nextId = maxId + 1;

    const QString createdAt = nowIso();
    QString thumb;
    writeThumbnail(slotId, nextId, thumbnail, &thumb);

    QJsonObject summary;
    summary.insert(QStringLiteral("room"), room);
    summary.insert(QStringLiteral("label"), label);

    QJsonObject node;
    node.insert(QStringLiteral("id"), nextId);
    node.insert(QStringLiteral("parent"), parent);
    node.insert(QStringLiteral("kind"), kind);
    node.insert(QStringLiteral("createdAt"), createdAt);
    node.insert(QStringLiteral("playtime"), playtimeSeconds);
    node.insert(QStringLiteral("summary"), summary);
    node.insert(QStringLiteral("thumb"), thumb);
    node.insert(QStringLiteral("state"), state);
    nodes.append(node);

    slot.insert(QStringLiteral("nextNodeId"), nextId + 1);
    slot.insert(QStringLiteral("lastPlayedAt"), createdAt);
    root.insert(QStringLiteral("slot"), slot);
    root.insert(QStringLiteral("head"), nextId);
    root.insert(QStringLiteral("nodes"), nodes);

    if (!writeSlotFile(slotId, root, errorMessage))
        return false;
    if (nodeId != nullptr)
        *nodeId = nextId;
    return true;
}

bool SaveSlotStore::loadNodeState(const QString &slotId, int nodeId,
                                  QJsonObject *state, QString *errorMessage) const
{
    if (state == nullptr) {
        setError(errorMessage, QStringLiteral("状态输出为空。"));
        return false;
    }
    *state = {};

    QJsonObject root;
    if (!readSlotFile(slotId, &root, errorMessage))
        return false;
    for (const QJsonValue &value : root.value(QStringLiteral("nodes")).toArray()) {
        const QJsonObject node = value.toObject();
        if (node.value(QStringLiteral("id")).toInt(-1) == nodeId) {
            *state = node.value(QStringLiteral("state")).toObject();
            return true;
        }
    }
    setError(errorMessage, QStringLiteral("找不到存档节点：")
                               + QString::number(nodeId));
    return false;
}

bool SaveSlotStore::setHead(const QString &slotId, int nodeId,
                            QString *errorMessage) const
{
    QJsonObject root;
    if (!readSlotFile(slotId, &root, errorMessage))
        return false;

    bool found = false;
    for (const QJsonValue &value : root.value(QStringLiteral("nodes")).toArray()) {
        if (value.toObject().value(QStringLiteral("id")).toInt(-1) == nodeId) {
            found = true;
            break;
        }
    }
    if (!found) {
        setError(errorMessage, QStringLiteral("找不到存档节点：")
                                   + QString::number(nodeId));
        return false;
    }

    root.insert(QStringLiteral("head"), nodeId);
    QJsonObject slot = root.value(QStringLiteral("slot")).toObject();
    slot.insert(QStringLiteral("lastPlayedAt"), nowIso());
    root.insert(QStringLiteral("slot"), slot);
    return writeSlotFile(slotId, root, errorMessage);
}

bool SaveSlotStore::deleteNode(const QString &slotId, int nodeId,
                               QString *errorMessage) const
{
    QJsonObject root;
    if (!readSlotFile(slotId, &root, errorMessage))
        return false;

    QJsonArray nodes = root.value(QStringLiteral("nodes")).toArray();
    int index = -1;
    int parent = -1;
    for (int i = 0; i < nodes.size(); ++i) {
        const QJsonObject node = nodes.at(i).toObject();
        if (node.value(QStringLiteral("id")).toInt(-1) == nodeId) {
            index = i;
            parent = node.value(QStringLiteral("parent")).toInt(-1);
            break;
        }
    }
    if (index < 0) {
        setError(errorMessage, QStringLiteral("找不到存档节点：")
                                   + QString::number(nodeId));
        return false;
    }
    if (parent == -1) {
        setError(errorMessage, QStringLiteral("起始节点不能删除。"));
        return false;
    }

    for (int i = 0; i < nodes.size(); ++i) {
        QJsonObject node = nodes.at(i).toObject();
        if (node.value(QStringLiteral("parent")).toInt(-1) == nodeId) {
            node.insert(QStringLiteral("parent"), parent);
            nodes.replace(i, node);
        }
    }
    nodes.removeAt(index);

    root.insert(QStringLiteral("nodes"), nodes);
    if (root.value(QStringLiteral("head")).toInt(-1) == nodeId)
        root.insert(QStringLiteral("head"), parent);

    if (!writeSlotFile(slotId, root, errorMessage))
        return false;

    // 先写 slot.json 再删图；失败最多留下孤儿缩略图。
    const QString thumbDir = QDir::cleanPath(slotDirectory(slotId)
                                             + QLatin1Char('/') + kThumbDir);
    for (const QString &ext : {QStringLiteral("jpg"), QStringLiteral("png")}) {
        QFile::remove(QDir(thumbDir).filePath(QString::number(nodeId)
                                              + QLatin1Char('.') + ext));
    }
    return true;
}

bool SaveSlotStore::deleteSlot(const QString &slotId, QString *errorMessage) const
{
    if (!validSlotId(slotId)) {
        setError(errorMessage, QStringLiteral("非法槽位 id：") + slotId);
        return false;
    }
    QDir dir(slotDirectory(slotId));
    if (!dir.exists())
        return true;
    if (!dir.removeRecursively()) {
        setError(errorMessage, QStringLiteral("无法删除存档槽位：") + slotId);
        return false;
    }
    return true;
}

QStringList SaveSlotStore::photoMediaRefs() const
{
    QStringList refs;
    const QDir slotsDir(QDir::cleanPath(savesRoot() + QLatin1Char('/') + kSlotsDir));
    if (!slotsDir.exists())
        return refs;

    const QFileInfoList entries = slotsDir.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &entry : entries) {
        QJsonObject root;
        QString ignored;
        if (!readSlotFile(entry.fileName(), &root, &ignored))
            continue;
        for (const QJsonValue &value :
             root.value(QStringLiteral("nodes")).toArray()) {
            const QJsonObject state =
                value.toObject().value(QStringLiteral("state")).toObject();
            for (const QJsonValue &photo :
                 state.value(QStringLiteral("photos")).toArray()) {
                const QString media =
                    photo.toObject().value(QStringLiteral("media")).toString();
                if (!media.isEmpty())
                    refs.append(media);
            }
        }
    }
    return refs;
}

quint64 SaveSlotStore::savesFolderBytes()
{
    quint64 total = 0;
    const QString root = savesRoot();
    if (!QDir(root).exists())
        return 0;
    QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += quint64(it.fileInfo().size());
    }
    return total;
}

QString SaveSlotStore::slotNotesPath(const QString &slotId)
{
    return QDir::cleanPath(slotDirectory(slotId) + QStringLiteral("/notes.txt"));
}

QString SaveSlotStore::pendingNotesPath()
{
    return QDir::cleanPath(savesRoot() + QStringLiteral("/notes-pending.txt"));
}
