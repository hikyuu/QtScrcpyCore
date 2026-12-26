#ifndef GAMEINPUTSESSION_H
#define GAMEINPUTSESSION_H

#include <QSize>

#include "keymap.h"
#include "touchmanager.h"

class GameLoop;
class TouchSlots;

// 各输入交互模块共享的只读资源与会话状态。
// 由 InputConvertGame 在构造时绑定，生命周期贯穿整个转换器：
// keyMap / showSize 指向 InputConvertGame 持有的对象，更新时会同步生效。
struct GameInputSession
{
    const KeyMap *keyMap = nullptr;
    const QSize *showSize = nullptr;
    TouchManager *touchManager = nullptr;
    TouchSlots *touchSlots = nullptr;
    GameLoop *loop = nullptr;
    QObject *receiver = nullptr;
    bool pointerMode = false;
};

#endif // GAMEINPUTSESSION_H
