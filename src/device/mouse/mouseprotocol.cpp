#include "mouseprotocol.h"

#include <QDataStream>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace mouseprotocol
{

quint32 encodeCursorFlags(const bool hideCursor, const bool lolCursor, const bool attackCursor)
{
    quint32 flags = hideCursor ? kCursorFlagGameMap : 0u;
    if (lolCursor) {
        flags |= kCursorFlagLolCursor;
        if (attackCursor) {
            flags |= kCursorFlagAttackCursor;
        }
    }
    return flags;
}

QByteArray encodeCursorPacket(const double x, const double y, const quint32 flags)
{
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    stream << static_cast<float>(x) << static_cast<float>(y) << flags;
    Q_ASSERT(data.size() == kCursorPacketSize);
    return data;
}

QByteArray encodeCursorPacket(const EncodedCursor &cursor)
{
    return encodeCursorPacket(cursor.x, cursor.y, encodeCursorFlags(cursor.hideCursor, cursor.lolCursor, cursor.attackCursor));
}

ForegroundLineResult parseForegroundLine(const QByteArray &line)
{
    ForegroundLineResult result;
    const QByteArray trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
        return result;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(trimmed, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return result;
    }
    const QJsonObject obj = doc.object();
    if (obj.value(QStringLiteral("type")).toString() != QStringLiteral("foreground")) {
        return result;
    }
    const QString pkg = obj.value(QStringLiteral("pkg")).toString().trimmed();
    if (pkg.isEmpty()) {
        return result;
    }
    result.valid = true;
    result.package = pkg;
    return result;
}

QVector<QString> extractForegroundPackages(QByteArray &buffer,
                                           QString &lastPackage,
                                           const QByteArray &data,
                                           const int maxBufferSize)
{
    buffer.append(data);
    QVector<QString> changed;
    for (;;) {
        const int newline = buffer.indexOf('\n');
        if (newline < 0) {
            break;
        }
        const QByteArray line = buffer.left(newline);
        buffer.remove(0, newline + 1);
        if (line.trimmed().isEmpty()) {
            continue;
        }
        const ForegroundLineResult parsed = parseForegroundLine(line);
        if (!parsed.valid || parsed.package == lastPackage) {
            continue;
        }
        lastPackage = parsed.package;
        changed.append(parsed.package);
    }
    if (buffer.size() > maxBufferSize) {
        buffer.clear();
    }
    return changed;
}

} // namespace mouseprotocol
