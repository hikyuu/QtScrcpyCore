#ifndef MOUSEPROTOCOL_H
#define MOUSEPROTOCOL_H

#include <QByteArray>
#include <QString>
#include <QVector>
#include <QtGlobal>

// 光标数据 socket 的线上协议与 foreground 回传行解析（纯函数、QtCore-only，可独立单测）
namespace mouseprotocol
{

// 二进制帧：小端 float x(4) + float y(4) + uint32 flags(4) = 12 字节
const int kCursorPacketSize = 12;
enum CursorFlag : quint32
{
    // bit0 在现有实现中由 hideMouseCursor 驱动（历史名字为 gameMap），与 Android 端对应
    kCursorFlagGameMap = 0x1,
    // 心跳帧（无坐标语义）
    kCursorFlagKeepAlive = 0x2,
    // 订阅前台包名：与 KEEPALIVE 同时置位，旧版 APK 会按心跳帧忽略，不会移动指针
    kCursorFlagSubscribeForeground = 0x4,
    // lolm 自定义映射时使用 LOL 端游指针样式（可单独使用，跟随鼠标坐标）
    kCursorFlagLolCursor = 0x8,
    // 普通攻击期间使用红剑指针（仅 LOL_CURSOR 置位时生效）
    kCursorFlagAttackCursor = 0x10,
};
// 前台包名回传为 UTF-8 JSON 行，单行缓冲区上限防止异常数据无限增长
const int kMaxForegroundReadBuffer = 64 * 1024;

struct EncodedCursor
{
    double x = 0.5;
    double y = 0.5;
    bool hideCursor = false;
    bool lolCursor = false;
    bool attackCursor = false;
};

struct ForegroundLineResult
{
    bool valid = false;
    QString package;
};

// 编码光标帧 flags：attack 仅在 lol 样式置位时生效
quint32 encodeCursorFlags(bool hideCursor, bool lolCursor, bool attackCursor);
// 编码 12 字节二进制帧
QByteArray encodeCursorPacket(double x, double y, quint32 flags);
QByteArray encodeCursorPacket(const EncodedCursor &cursor);

// 解析单行 foreground JSON：自动 trim；空行/坏 JSON/非 foreground/空包名返回 valid=false
ForegroundLineResult parseForegroundLine(const QByteArray &line);

// 处理 socket 新读到的字节流：切分完整行、解析并按 lastPackage 去重，返回本次发生变化的包名（按行顺序）；
// 未完成的半行留在 buffer 中，buffer 超过 maxBufferSize 时清空（与原先 onReadyRead 行为一致）
QVector<QString> extractForegroundPackages(QByteArray &buffer,
                                           QString &lastPackage,
                                           const QByteArray &data,
                                           int maxBufferSize = kMaxForegroundReadBuffer);

} // namespace mouseprotocol

#endif // MOUSEPROTOCOL_H
