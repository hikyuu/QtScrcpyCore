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
    // 只读回环探测：前 4 字节为 uint32 序号，设备端立即回一行 {"type":"pong","seq":N}；
    // 同时置位 KEEPALIVE，旧版 APK 会按心跳帧忽略而不会移动指针
    kCursorFlagPing = 0x20,
    // MOBA 模式按住 Ctrl（Ctrl+左键直接注入触摸）期间使用 Ctrl 指针（仅 LOL_CURSOR 置位时生效）
    kCursorFlagCtrlCursor = 0x40,
    // 鼠标活动信号：与 KEEPALIVE 同时置位，仅刷新设备端空闲隐藏计时并重新显示指针，不更新坐标
    kCursorFlagActivity = 0x80,
};
// 前台包名/回环 pong 回传为 UTF-8 JSON 行，单行缓冲区上限防止异常数据无限增长
const int kMaxForegroundReadBuffer = 64 * 1024;

struct EncodedCursor
{
    double x = 0.5;
    double y = 0.5;
    bool hideCursor = false;
    bool lolCursor = false;
    bool attackCursor = false;
    bool ctrlCursor = false;
};

struct ForegroundLineResult
{
    bool valid = false;
    QString package;
};

struct PongLineResult
{
    bool valid = false;
    quint32 sequence = 0;
};

struct IncomingLineEvents
{
    QVector<QString> foregroundPackages;
    QVector<quint32> pongSequences;
};

// 编码光标帧 flags：attack / ctrl 仅在 lol 样式置位时生效
quint32 encodeCursorFlags(bool hideCursor, bool lolCursor, bool attackCursor, bool ctrlCursor);
// 编码 12 字节二进制帧
QByteArray encodeCursorPacket(double x, double y, quint32 flags);
QByteArray encodeCursorPacket(const EncodedCursor &cursor);
// 编码只读回环 PING 帧：uint32 序号 + uint32 保留(0) + flags(PING|KEEPALIVE)，小端
QByteArray encodePingPacket(quint32 sequence);
// 编码鼠标活动帧：x/y 置 0 + flags(KEEPALIVE|ACTIVITY)，旧版 APK 会按心跳忽略
QByteArray encodeActivityPacket();

// 解析单行 foreground JSON：自动 trim；空行/坏 JSON/非 foreground/空包名返回 valid=false
ForegroundLineResult parseForegroundLine(const QByteArray &line);
// 解析单行 pong JSON：type 必须为 pong，seq 必须是 [0, 0xffffffff] 内整数
PongLineResult parsePongLine(const QByteArray &line);

// 处理 socket 新读到的字节流：切分完整行，分离 foreground 与 pong 事件；
// foreground 仍按 lastPackage 去重；未完成半行留在 buffer，超限清空
IncomingLineEvents processIncomingLines(QByteArray &buffer,
                                        QString &lastPackage,
                                        const QByteArray &data,
                                        int maxBufferSize = kMaxForegroundReadBuffer);

// 兼容旧调用：只返回本次发生变化的 foreground 包名
QVector<QString> extractForegroundPackages(QByteArray &buffer,
                                           QString &lastPackage,
                                           const QByteArray &data,
                                           int maxBufferSize = kMaxForegroundReadBuffer);

} // namespace mouseprotocol

#endif // MOUSEPROTOCOL_H
