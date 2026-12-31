#include "mouseprotocol.h"

#include <QDataStream>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>

#include <cmath>

namespace mouseprotocol
{

quint32 encodeCursorFlags(const bool hideCursor, const bool lolCursor, const bool attackCursor, const bool ctrlCursor)
{
    quint32 flags = hideCursor ? kCursorFlagGameMap : 0u;
    if (lolCursor) {
        flags |= kCursorFlagLolCursor;
        if (attackCursor) {
            flags |= kCursorFlagAttackCursor;
        }
        if (ctrlCursor) {
            flags |= kCursorFlagCtrlCursor;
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
    return encodeCursorPacket(cursor.x, cursor.y, encodeCursorFlags(cursor.hideCursor, cursor.lolCursor, cursor.attackCursor, cursor.ctrlCursor));
}

QByteArray encodePingPacket(const quint32 sequence)
{
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream << sequence << quint32(0) << quint32(kCursorFlagPing | kCursorFlagKeepAlive);
    Q_ASSERT(data.size() == kCursorPacketSize);
    return data;
}

QByteArray encodeActivityPacket()
{
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream << quint32(0) << quint32(0) << quint32(kCursorFlagKeepAlive | kCursorFlagActivity);
    Q_ASSERT(data.size() == kCursorPacketSize);
    return data;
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

PongLineResult parsePongLine(const QByteArray &line)
{
    PongLineResult result;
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
    if (obj.value(QStringLiteral("type")).toString() != QStringLiteral("pong")) {
        return result;
    }
    const QJsonValue seqValue = obj.value(QStringLiteral("seq"));
    if (!seqValue.isDouble()) {
        return result;
    }
    const double seq = seqValue.toDouble();
    if (seq < 0.0 || seq > 4294967295.0 || std::floor(seq) != seq) {
        return result;
    }
    result.valid = true;
    result.sequence = static_cast<quint32>(seq);
    return result;
}

IncomingLineEvents processIncomingLines(QByteArray &buffer,
                                        QString &lastPackage,
                                        const QByteArray &data,
                                        const int maxBufferSize)
{
    buffer.append(data);
    IncomingLineEvents events;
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
        const PongLineResult pong = parsePongLine(line);
        if (pong.valid) {
            events.pongSequences.append(pong.sequence);
            continue;
        }
        const ForegroundLineResult parsed = parseForegroundLine(line);
        if (!parsed.valid || parsed.package == lastPackage) {
            continue;
        }
        lastPackage = parsed.package;
        events.foregroundPackages.append(parsed.package);
    }
    if (buffer.size() > maxBufferSize) {
        buffer.clear();
    }
    return events;
}

QVector<QString> extractForegroundPackages(QByteArray &buffer,
                                           QString &lastPackage,
                                           const QByteArray &data,
                                           const int maxBufferSize)
{
    return processIncomingLines(buffer, lastPackage, data, maxBufferSize).foregroundPackages;
}

} // namespace mouseprotocol
