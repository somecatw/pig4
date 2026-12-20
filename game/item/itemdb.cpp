#include "itemdb.h"

#include "diary.h"
#include "item.h"
#include "itemicons.h"
#include "shardart.h"
#include "items/chestitem.h"
#include "items/doorcarditem.h"
#include "items/magnifieritem.h"
#include "items/moonblockitem.h"
#include "items/paperitem.h"

#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <algorithm>

namespace {

QImage imageFromSpec(const QJsonValue &spec, const QString &id)
{
    if (spec.isString()) {
        const QImage image = ItemIcons::imageIcon(spec.toString());
        if (!image.isNull())
            return image;
    } else if (spec.isObject()) {
        const QJsonObject o = spec.toObject();
        const QString kind = o.value(QStringLiteral("kind")).toString();
        if (kind == QStringLiteral("key")) {
            const QString metal = o.value(QStringLiteral("metal")).toString();
            QColor color = ItemIcons::silver();
            if (metal == QStringLiteral("bronze"))
                color = ItemIcons::bronze();
            else if (metal == QStringLiteral("gold"))
                color = ItemIcons::gold();
            return ItemIcons::keyIcon(color,
                                      o.value(QStringLiteral("number")).toInt(0));
        }
        if (kind == QStringLiteral("shard")) {
            const QString color = o.value(QStringLiteral("color")).toString();
            if (color.compare(QStringLiteral("pink"), Qt::CaseInsensitive) == 0)
                return ItemIcons::pinkShardIcon();
            if (color.compare(QStringLiteral("blue"), Qt::CaseInsensitive) == 0)
                return ItemIcons::blueShardIcon();
            if (color.compare(QStringLiteral("orange"), Qt::CaseInsensitive) == 0)
                return ItemIcons::orangeShardIcon();
            if (color.compare(QStringLiteral("cyan"), Qt::CaseInsensitive) == 0)
                return ItemIcons::cyanShardIcon();
            if (color.compare(QStringLiteral("red"), Qt::CaseInsensitive) == 0)
                return ShardArt::redIcon();
            if (color.compare(QStringLiteral("yellow"), Qt::CaseInsensitive) == 0)
                return ShardArt::yellowIcon();
            if (color.compare(QStringLiteral("purple"), Qt::CaseInsensitive) == 0)
                return ShardArt::purpleIcon();
            if (color.compare(QStringLiteral("green"), Qt::CaseInsensitive) == 0)
                return ShardArt::greenIcon();
            if (color.compare(QStringLiteral("sky_blue"), Qt::CaseInsensitive) == 0)
                return ShardArt::skyBlueIcon();
        }
        if (kind == QStringLiteral("coin"))
            return ItemIcons::coinIcon();
        if (kind == QStringLiteral("moon"))
            return ItemIcons::moonBlockIcon();
        if (kind == QStringLiteral("shoes"))
            return ItemIcons::shoesIcon();
        if (kind == QStringLiteral("image"))
            return ItemIcons::imageIcon(o.value(QStringLiteral("file")).toString());
        if (kind == QStringLiteral("chest_coin"))
            return ItemIcons::chestCoinSlotIcon(false);
        if (kind == QStringLiteral("chest_coin_open"))
            return ItemIcons::chestCoinSlotIcon(true);
    }

    const QImage fallback = ItemIcons::imageIcon(id + QStringLiteral(".png"));
    if (fallback.isNull())
        qWarning() << "item icon missing:" << id;
    return fallback;
}

// 日记封面是共用画框，有效像素只在右半幅；裁到不透明包围盒后，
// 背包格子里的缩略图才会居中。
QImage trimToContent(const QImage &image)
{
    if (image.isNull())
        return image;
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    int minX = argb.width();
    int minY = argb.height();
    int maxX = -1;
    int maxY = -1;
    for (int y = 0; y < argb.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
        for (int x = 0; x < argb.width(); ++x) {
            if (qAlpha(line[x]) == 0)
                continue;
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
    }
    if (maxX < 0)
        return image;
    return image.copy(QRect(minX, minY, maxX - minX + 1, maxY - minY + 1));
}

QList<ItemCombine> parseCombines(const QJsonObject &o)
{
    QList<ItemCombine> combines;
    for (const QJsonValue &value : o.value(QStringLiteral("combines")).toArray()) {
        const QJsonObject entry = value.toObject();
        ItemCombine combine;
        combine.with = entry.value(QStringLiteral("with")).toString();
        combine.result = entry.value(QStringLiteral("result")).toString();
        combine.notice = entry.value(QStringLiteral("notice")).toString();
        if (!combine.with.isEmpty() && !combine.result.isEmpty())
            combines.push_back(combine);
    }
    return combines;
}

Item *createItem(const QString &id, const QJsonObject &o)
{
    QString name = o.value(QStringLiteral("name")).toString();
    if (name.isEmpty()) {
        qWarning() << "item has no name:" << id;
        name = id;
    }
    const QString description = o.value(QStringLiteral("description")).toString();
    const QImage icon = imageFromSpec(o.value(QStringLiteral("icon")), id);
    const QString type = o.value(QStringLiteral("type")).toString();

    Item *item = nullptr;
    if (type == QStringLiteral("blood_paper")) {
        item = new BloodPaperItem(id, name, description, icon);
    } else if (type == QStringLiteral("paper")) {
        item = new PaperItem(id, name, description, icon, false);
    } else if (type == QStringLiteral("paper_wet")) {
        item = new PaperItem(id, name, description, icon, true);
    } else if (type == QStringLiteral("moon_block")) {
        item = new MoonBlockItem(id, name, description, icon);
    } else if (type == QStringLiteral("door_card")) {
        item = new DoorCardItem(id, name, description, icon);
    } else if (type == QStringLiteral("magnifier")) {
        item = new MagnifierItem(id, name, description, icon);
    } else if (type == QStringLiteral("diary")) {
        QStringList pages;
        for (const QJsonValue &value : o.value(QStringLiteral("pages")).toArray())
            pages.push_back(value.toString());
        item = new DiaryItem(id, name, description,
                             trimToContent(ItemIcons::diaryCoverIcon()), pages);
    } else if (type == QStringLiteral("chest")) {
        const QJsonValue openSpec = o.value(QStringLiteral("openIcon"));
        const QImage openIcon = openSpec.isObject()
            ? imageFromSpec(openSpec, id + QStringLiteral("_open"))
            : ItemIcons::imageIcon(openSpec.toString());
        const QString unlockWith = o.value(QStringLiteral("unlockWith")).toString();
        const QString gives = o.value(QStringLiteral("gives")).toString();
        if (unlockWith.isEmpty() || gives.isEmpty())
            qWarning() << "chest item missing unlockWith/gives:" << id;
        item = new ChestItem(id, name, description, icon, openIcon,
                             unlockWith, gives);
    } else {
        item = new Item(id, name, description, icon);
    }

    item->setCombines(parseCombines(o));
    return item;
}

} // namespace

ItemDatabase::~ItemDatabase()
{
    qDeleteAll(m_items);
}

bool ItemDatabase::load(const QString &itemsJsonPath, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();

    QFile file(itemsJsonPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("无法读取道具表：") + itemsJsonPath;
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorMessage != nullptr)
            *errorMessage = QStringLiteral("道具表格式错误：") + parseError.errorString();
        return false;
    }

    const QJsonObject items = doc.object().value(QStringLiteral("items")).toObject();
    for (auto it = items.constBegin(); it != items.constEnd(); ++it) {
        if (m_items.contains(it.key())) {
            qWarning() << "duplicate item id:" << it.key();
            continue;
        }
        Item *item = createItem(it.key(), it.value().toObject());
        m_items.insert(it.key(), item);
        m_order.push_back(item);
    }

    qDebug() << "item database loaded:" << m_items.size() << "items from"
             << itemsJsonPath;
    return true;
}

QStringList ItemDatabase::ids() const
{
    QStringList result;
    result.reserve(m_order.size());
    for (const Item *item : m_order)
        result.append(item->id());
    result.sort();
    return result;
}
