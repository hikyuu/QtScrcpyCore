#include "attackgesture.h"

#include <QDebug>
#include <QRandomGenerator>
#include <QTimer>
#include <QtMath>

#include <cmath>
#include <utility>

namespace
{

// 与 generatePos(pos, 0.01) 同公式的轻量抖动（QtCore-only，避免把 QtGui 头文件拉进本模块）
QPointF jitterPos(const QPointF &pos, double radius = 0.01, double k = 3.0)
{
    const double theta = QRandomGenerator::global()->generateDouble() * 2 * M_PI;
    const double u = QRandomGenerator::global()->generateDouble();
    const double r = radius * std::pow(u, 1.0 / k);
    return QPointF(pos.x() + r * std::cos(theta), pos.y() + r * std::sin(theta));
}

} // namespace

AttackGesture::AttackGesture(TouchManager *touchManager, Scheduler scheduler, RandomInt randomInt)
    : m_touchManager(touchManager), m_scheduler(std::move(scheduler)), m_randomInt(std::move(randomInt)), m_alive(std::make_shared<bool>(true))
{
    if (!m_scheduler) {
        m_scheduler = [](int ms, std::function<void()> callback) {
            QTimer::singleShot(ms, [callback]() { callback(); });
        };
    }
    if (!m_randomInt) {
        m_randomInt = [](int minInclusive, int maxExclusive) {
            return QRandomGenerator::global()->bounded(minInclusive, maxExclusive);
        };
    }
}

AttackGesture::~AttackGesture()
{
    // 订阅出去的回调可能晚于本对象触发（测试假时钟），用共享存活标记兜底
    *m_alive = false;
}

int AttackGesture::clickIntervalFromRate(const double rate)
{
    int clickInterval = rate > 0 ? static_cast<int>(1000.0 / rate) : 100;
    if (clickInterval < 100) {
        clickInterval = 100;
    }
    return clickInterval;
}

void AttackGesture::startBurst(const int key, const QPointF &pos, const double rate)
{
    m_burstKeys.insert(key);
    m_burstTokens.insert(key, ++m_burstSerial);
    cycleClick(pos, clickIntervalFromRate(rate), key);
}

void AttackGesture::stopBurst(const int key)
{
    m_burstKeys.remove(key);
}

void AttackGesture::schedule(const int ms, const std::function<void()> &callback)
{
    const std::shared_ptr<bool> alive = m_alive;
    m_scheduler(ms, [alive, callback]() {
        if (!*alive) {
            return;
        }
        callback();
    });
}

void AttackGesture::cycleClick(const QPointF &pos, const int clickInterval, const int key)
{
    const QPointF processedPos = jitterPos(pos, 0.01);
    // 捕获本次循环的 token，切换目标/重启连点后旧回调发现 token 不一致会直接退出
    const quint64 token = m_burstTokens.value(key, 0);

    TouchManager::TouchHandle h;
    if (m_touchManager && !paused()) {
        h = m_touchManager->begin(key, pos);
        if (h.valid()) {
            m_activeBurstHandles.insert(key, h);
        }
    }

    const int delay = m_randomInt(10, 20);
    const int nextClick = clickInterval - delay;
    schedule(delay, [this, key, token, h, processedPos, pos, nextClick, clickInterval]() {
        // 无论 token 是否失效，都必须先结束本次创建的触摸，避免普攻 pointer 悬挂
        if (h.valid() && m_touchManager) {
            const auto it = m_activeBurstHandles.find(key);
            if (it != m_activeBurstHandles.end() && it.value().id == h.id && it.value().generation == h.generation) {
                m_activeBurstHandles.erase(it);
            }
            m_touchManager->end(h, processedPos);
        }
        if (m_burstTokens.value(key, 0) != token) {
            return;
        }
        if (!m_burstKeys.contains(key)) {
            return;
        }
        schedule(nextClick, [this, key, token, pos, clickInterval]() {
            if (m_burstTokens.value(key, 0) != token) {
                return;
            }
            if (!m_burstKeys.contains(key)) {
                return;
            }
            cycleClick(pos, clickInterval, key);
        });
    });
}

void AttackGesture::releaseActiveBurstTouches()
{
    if (m_touchManager) {
        for (auto it = m_activeBurstHandles.constBegin(); it != m_activeBurstHandles.constEnd(); ++it) {
            m_touchManager->endActive(it.value());
        }
    }
    m_activeBurstHandles.clear();
}

void AttackGesture::detachAndClearBurstClicks()
{
    if (m_touchManager) {
        for (auto it = m_burstKeys.constBegin(); it != m_burstKeys.constEnd(); ++it) {
            const auto h = m_touchManager->handleForKey(*it);
            if (h.valid()) {
                m_touchManager->endActive(h);
            }
        }
    }
    m_burstKeys.clear();
}

quint64 AttackGesture::beginSkillInteraction(const int key)
{
    const quint64 token = ++m_skillPauseSerial;
    m_skillPauseTokens.insert(key, token);
    // 技能触摸必须优先拿到单指序列，先抬起当前仍按下的普攻连点触摸
    releaseActiveBurstTouches();
    return token;
}

void AttackGesture::endSkillInteraction(const int key, const quint64 token)
{
    auto it = m_skillPauseTokens.find(key);
    if (it != m_skillPauseTokens.end() && it.value() == token) {
        m_skillPauseTokens.erase(it);
    }
}

void AttackGesture::clearSkillInteraction(const int key)
{
    m_skillPauseTokens.remove(key);
    m_clickPauseTokens.remove(key);
    if (m_skillPauseTokens.isEmpty()) {
        m_skillActive = false;
    }
}

void AttackGesture::beginClickInteraction(const int key)
{
    m_clickPauseTokens.insert(key, beginSkillInteraction(key));
}

void AttackGesture::endClickInteraction(const int key)
{
    auto it = m_clickPauseTokens.find(key);
    if (it != m_clickPauseTokens.end()) {
        endSkillInteraction(key, it.value());
        m_clickPauseTokens.erase(it);
    }
}

void AttackGesture::setSkillActive(const bool active)
{
    m_skillActive = active;
}

bool AttackGesture::skillActive() const
{
    return m_skillActive;
}

bool AttackGesture::paused() const
{
    return !m_skillPauseTokens.isEmpty() || m_skillActive;
}

void AttackGesture::startAttackLoop(const int key, const AttackMode mode, const QPointF &clickPos)
{
    m_attackMode = mode;
    m_attackBasePos = clickPos;
    m_attackEndPos = clickPos;
    startBurst(key, clickPos, m_attackRate);
    qDebug() << "moba attack mode:" << static_cast<int>(mode) << "pos:" << clickPos;
}

void AttackGesture::pressAttack(const int key,
                                const AttackSettings &settings,
                                const bool shiftHeld,
                                const bool altHeld)
{
    if (m_attackKey != 0) {
        stopAttack();
    }
    m_attackKey = key;
    m_attackHoldKey = key;
    m_attackDragging = false;
    // 缓存节点坐标/频率，后续按下或松开修饰键时无需重新查表即可切换目标
    m_attackAttackPos = settings.attackPos;
    m_attackMinionPos = settings.minionPos;
    m_attackTowerPos = settings.towerPos;
    m_attackRate = settings.rate;
    m_shiftHeld = shiftHeld;
    m_altHeld = altHeld;

    if (m_shiftHeld) {
        startAttackLoop(key, AttackMode::Minion, m_attackMinionPos);
    } else if (m_altHeld) {
        startAttackLoop(key, AttackMode::Tower, m_attackTowerPos);
    } else {
        startAttackLoop(key, AttackMode::Attack, m_attackAttackPos);
    }
}

void AttackGesture::switchAttackTarget()
{
    if (m_attackKey == 0 || m_attackDragging) {
        return;
    }
    // 目标优先级：Shift 小兵 > Alt 拆塔 > 默认普攻中心
    AttackMode mode = AttackMode::Attack;
    QPointF clickPos = m_attackAttackPos;
    if (m_shiftHeld) {
        mode = AttackMode::Minion;
        clickPos = m_attackMinionPos;
    } else if (m_altHeld) {
        mode = AttackMode::Tower;
        clickPos = m_attackTowerPos;
    }
    if (mode == m_attackMode) {
        return;
    }
    // 保持普攻键按下身份不变，停止旧坐标连点并立即在新坐标重启循环
    const int key = m_attackKey;
    stopAttack();
    m_attackKey = key;
    startAttackLoop(key, mode, clickPos);
}

bool AttackGesture::onModifierChanged()
{
    if (m_attackKey != 0) {
        if (!m_attackDragging) {
            switchAttackTarget();
        }
        return true;
    }
    return false;
}

bool AttackGesture::setShiftHeld(const bool held)
{
    m_shiftHeld = held;
    return onModifierChanged();
}

bool AttackGesture::setAltHeld(const bool held)
{
    m_altHeld = held;
    return onModifierChanged();
}

bool AttackGesture::pressDirection(const int key, const QPointF &attackPos, const double skillRatio)
{
    if (m_attackKey != 0) {
        stopAttack();
    }
    m_attackKey = key;
    m_attackMode = AttackMode::MouseDirection;
    m_attackBasePos = attackPos;
    m_attackEndPos = attackPos;
    m_attackSkillRatio = skillRatio;

    TouchManager::TouchHandle h;
    if (m_touchManager) {
        h = m_touchManager->begin(m_attackKey, attackPos);
    }
    if (!h.valid()) {
        m_attackKey = 0;
        m_attackMode = AttackMode::None;
        m_attackDragging = false;
        return false;
    }
    m_attackDragging = true;
    return true;
}

void AttackGesture::moveAttack(const QPointF &localPos, const QSize &showSize, const QPointF &centerPos)
{
    if (m_attackMode != AttackMode::MouseDirection || !m_attackDragging) {
        return;
    }
    if (showSize.width() <= 0 || showSize.height() <= 0) {
        return;
    }
    const QPointF rawPos{ localPos.x() / showSize.width(), localPos.y() / showSize.height() };
    const QPointF distance = calcPerspectiveSkillDistance(rawPos, centerPos, m_attackSkillRatio);
    const QPointF endPos = m_attackBasePos + distance;
    m_attackEndPos = endPos;
    if (m_touchManager) {
        m_touchManager->move(m_touchManager->handleForKey(m_attackKey), endPos);
    }
}

void AttackGesture::release(const int key)
{
    // 普攻键抬起先清除按住标记；如果此时正在方位拖动（先按普攻再按 Space），
    // 只记录松开，让 Space 释放时不再恢复循环，不打断当前方位触摸
    if (m_attackHoldKey == key) {
        m_attackHoldKey = 0;
    }
    if (m_attackKey != key) {
        return;
    }
    // 方位模式抬起拖动触摸；循环模式从集合移除后，由已触发的定时器收尾抬起
    const bool wasDragging = m_attackDragging;
    if (wasDragging) {
        if (m_touchManager) {
            const auto h = m_touchManager->handleForKey(key);
            if (h.valid()) {
                m_touchManager->end(h, m_attackEndPos);
            }
        }
    } else {
        stopBurst(key);
    }
    m_attackDragging = false;
    m_attackMode = AttackMode::None;
    m_attackKey = 0;
    m_attackBasePos = QPointF();
    m_attackEndPos = QPointF();

    // Space 抬起时普攻键仍处于按下状态：按当前修饰键恢复对应坐标的循环点击
    if (wasDragging && m_attackHoldKey != 0) {
        const int holdKey = m_attackHoldKey;
        AttackMode mode = AttackMode::Attack;
        QPointF clickPos = m_attackAttackPos;
        if (m_shiftHeld) {
            mode = AttackMode::Minion;
            clickPos = m_attackMinionPos;
        } else if (m_altHeld) {
            mode = AttackMode::Tower;
            clickPos = m_attackTowerPos;
        }
        m_attackKey = holdKey;
        startAttackLoop(holdKey, mode, clickPos);
    }
}

void AttackGesture::stopAttack()
{
    // 强制结束当前普攻触摸（切换目标、方位键按下、失焦、重载 keymap 时使用），立即抬起触摸
    if (m_attackKey != 0) {
        if (m_touchManager) {
            const auto h = m_touchManager->handleForKey(m_attackKey);
            if (h.valid()) {
                m_touchManager->end(h, m_attackEndPos);
            }
        }
        stopBurst(m_attackKey);
    }
    m_attackDragging = false;
    m_attackMode = AttackMode::None;
    m_attackKey = 0;
    m_attackBasePos = QPointF();
    m_attackEndPos = QPointF();
}

void AttackGesture::resetAttack()
{
    stopAttack();
    m_attackHoldKey = 0;
    m_shiftHeld = false;
    m_altHeld = false;
}

bool AttackGesture::attackActive() const
{
    return m_attackKey != 0;
}

bool AttackGesture::directionDragging() const
{
    return m_attackMode == AttackMode::MouseDirection && m_attackDragging;
}

void AttackGesture::cancelAll()
{
    // 1) 结束当前普攻/方位触摸并清除按住/修饰键状态
    resetAttack();
    // 2) 先抬起仍记录的活动连点触摸，再按连点 key 集合兜底抬起
    releaseActiveBurstTouches();
    detachAndClearBurstClicks();
    // 3) 清空连点调度与暂停令牌：旧定时回调与旧 token 全部失效
    m_burstKeys.clear();
    m_burstTokens.clear();
    m_activeBurstHandles.clear();
    m_skillPauseTokens.clear();
    m_clickPauseTokens.clear();
    m_skillActive = false;
}

bool AttackGesture::pending() const
{
    return m_attackKey != 0 || !m_burstKeys.isEmpty() || !m_activeBurstHandles.isEmpty();
}

QPointF AttackGesture::calcPerspectiveSkillDistance(const QPointF &rawPos, const QPointF &centerPos, const double skillRatio)
{
    // 计算鼠标相对于角色中心的屏幕空间向量
    QPointF screenDelta = rawPos - centerPos;

    // 椭圆参数
    const double radiusUp = 100;  // 虚拟↑半径
    const double radiusDown = 75; // 虚拟↓半径
    const double radiusX = 75;    // 虚拟X半径

    // 1. 计算输入向量的极坐标（角度和距离）
    const double angle = std::atan2(screenDelta.y(), screenDelta.x());
    const double inputDistance = std::sqrt(screenDelta.x() * screenDelta.x() + screenDelta.y() * screenDelta.y());

    if (inputDistance < 1e-6) {
        return { 0, 0 };
    }

    // 2. 根据Y方向选择对应的椭圆半径
    const double ellipseRadiusY = (screenDelta.y() < 0) ? radiusUp : radiusDown;

    // 3. 计算该角度下椭圆边界到中心的距离
    const double cosAngle = std::cos(angle);
    const double sinAngle = std::sin(angle);

    const double ellipseX = radiusX * cosAngle;
    const double ellipseY = ellipseRadiusY * sinAngle;
    const double ellipseRadius = std::sqrt(ellipseX * ellipseX + ellipseY * ellipseY);

    // 4. 计算映射比例
    const double standardCircleRadius = 100.0;
    const double mappingScale = ellipseRadius / standardCircleRadius;

    // 5. 应用映射和灵敏度
    QPointF worldDistance{ screenDelta.x() * mappingScale / skillRatio, screenDelta.y() * mappingScale / skillRatio };

    return worldDistance;
}
