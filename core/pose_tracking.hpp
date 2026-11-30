#pragma once
#include "shm_protocol.hpp"
namespace mevr {
// Optional flags in wire v2; no layout/version change. A hand bit means
// tracked POSITION only. Head requires tracked position and orientation.
constexpr uint32_t kViewsTrackingKnown = 1u << 4;
constexpr uint32_t kViewsHeadTracked = 1u << 5;
constexpr uint32_t kViewsLeftPositionTracked = 1u << 6;
constexpr uint32_t kViewsRightPositionTracked = 1u << 7;
constexpr uint32_t kViewsLeftTriggerTouch = 1u << 8;    // капацитивный сенсор триггера (палец лежит на спуске); отдельно от маски трекинга
constexpr uint32_t kViewsRightTriggerTouch = 1u << 9;
constexpr uint32_t kViewsTrackingMask = 0xf0u;
struct ViewsTracking { bool known = false, head = false; bool hand[2] = {false, false}; };
inline ViewsTracking ReadViewsTracking(const ViewsPayload& v) {
    ViewsTracking t;
    t.known = (v.flags & kViewsTrackingKnown) != 0;
    if (!t.known) return t;
    t.head = (v.flags & kViewsHeadTracked) != 0;
    t.hand[0] = (v.flags & kViewsLeftPositionTracked) != 0;
    t.hand[1] = (v.flags & kViewsRightPositionTracked) != 0;
    return t;
}
inline void SetViewsTracking(ViewsPayload& v, bool head, bool left, bool right) {
    v.flags = (v.flags & ~kViewsTrackingMask) | kViewsTrackingKnown
        | (head ? kViewsHeadTracked : 0u)
        | (left ? kViewsLeftPositionTracked : 0u)
        | (right ? kViewsRightPositionTracked : 0u);
}
}
