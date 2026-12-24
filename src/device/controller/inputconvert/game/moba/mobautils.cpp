#include "../gameinputcontext.h"
#include "../attackgesture.h"

QPointF GameInputContext::calcPerspectiveSkillDistance(const QPointF &rawPos, const QPointF &centerPos, double skillRatio)
{
    return AttackGesture::calcPerspectiveSkillDistance(rawPos, centerPos, skillRatio);
}
