#ifndef SAVESLOT_H
#define SAVESLOT_H

#include "endings.h"

#include <QDateTime>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// 存档树的数据层（不含 GUI）。
//
// 绿色存档：默认放在 exe 旁边（macOS 放在 .app 同级的 saves/），可用
// PIG4_SAVE_DIR 覆盖。一个槽位 = 一次新游戏，一个目录：
//
//   saves/slots/<slotId>/slot.json
//   saves/slots/<slotId>/thumbs/<nodeId>.jpg
//
// slot.json 里是一棵树：每个节点记自己的 parent（root 为 -1），head 指向
// 当前所在节点；手动和自动存档都挂在 head 下面。缩略图是旁挂文件，不放 base64。
struct SaveNodeInfo
{
    int id = 0;
    int parent = -1;
    QString kind;            // root / manual / auto
    QString createdAt;       // ISO 8601
    int playtime = 0;        // 本次新游戏累计秒
    QString room;
    QString label;
    QString thumb;           // 相对槽位目录，例如 thumbs/3.jpg
};

struct SaveSlotInfo
{
    QString id;
    QString createdAt;
    QString lastPlayedAt;
    QString title;
    int head = -1;
    int nodeCount = 0;
};

class SaveSlotStore
{
public:
    struct SlotData
    {
        SaveSlotInfo info;
        QList<SaveNodeInfo> nodes;
    };

    // 根目录：PIG4_SAVE_DIR > macOS .app 同级的 saves/ > exe 同级的 saves/。
    static QString savesRoot();
    // 结局记录独立于各槽位的时间线，回溯和新游戏都保留。
    static bool hasEnding(const QString &id);
    static EndingResult endingResult(const QString &id);
    static bool recordEnding(const QString &id, const EndingResult &result = {});
    static QString slotDirectory(const QString &slotId);
    static QString slotFilePath(const QString &slotId);

    // 列出所有合法槽位（按 createdAt 倒序）。
    bool listSlots(QList<SaveSlotInfo> *outSlots,
                   QString *errorMessage = nullptr) const;

    // 新建槽位并写入根节点。thumbnail 可为空。
    // rootCreatedAt 为空时取当前时间；新游戏根节点用它记开局时间。
    bool createSlot(const QJsonObject &state, const QString &room,
                    const QString &label, int playtimeSeconds,
                    const QImage &thumbnail, SaveSlotInfo *created,
                    QString *errorMessage = nullptr,
                    const QDateTime &rootCreatedAt = QDateTime()) const;

    // 读槽位元数据与节点树（不含节点 state，按需 loadNodeState）。
    bool loadSlot(const QString &slotId, SlotData *data,
                  QString *errorMessage = nullptr) const;

    // 在槽位当前 head 下追加一个节点，并更新 head。
    bool appendNode(const QString &slotId, const QJsonObject &state,
                    const QString &kind, const QString &room,
                    const QString &label, int playtimeSeconds,
                    const QImage &thumbnail, int *nodeId,
                    QString *errorMessage = nullptr) const;

    bool loadNodeState(const QString &slotId, int nodeId, QJsonObject *state,
                       QString *errorMessage = nullptr) const;
    bool setHead(const QString &slotId, int nodeId,
                 QString *errorMessage = nullptr) const;
    // 删除单个节点：子节点改挂到它的父节点，head 指到它时回退到父节点。
    // 根节点不可删。id 不复用。
    bool deleteNode(const QString &slotId, int nodeId,
                    QString *errorMessage = nullptr) const;
    bool deleteSlot(const QString &slotId, QString *errorMessage = nullptr) const;

    // 所有节点快照里 photos[].media 的引用（共享媒体池回收用）。
    QStringList photoMediaRefs() const;
    // saves/ 目录总字节数（槽位、缩略图、媒体池、笔记）。
    static quint64 savesFolderBytes();

    // 槽位内的纯文本笔记；新游戏首次存档前用 pending 文件。
    static QString slotNotesPath(const QString &slotId);
    static QString pendingNotesPath();

private:
    bool readSlotFile(const QString &slotId, QJsonObject *root,
                      QString *errorMessage) const;
    bool writeSlotFile(const QString &slotId, const QJsonObject &root,
                       QString *errorMessage) const;
    static bool writeThumbnail(const QString &slotId, int nodeId,
                               const QImage &image, QString *relativePath);
};

#endif // SAVESLOT_H
