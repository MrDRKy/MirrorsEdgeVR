#include "harness.hpp"
#include "../core/door_punch_policy.hpp"
using mevr::DoorOpenSource;

namespace {
mevr::DoorPolicyIn In(bool punchOnly, bool glass, DoorOpenSource src) {
    mevr::DoorPolicyIn i;
    i.punchOnly = punchOnly;
    i.targetIsGlass = glass;
    i.source = src;
    return i;
}
}  // namespace

TEST(door_policy_legacy_allows_kick_and_punch) {
    // punchOnly=false, targetIsGlass=false: автопинок и руковые источники открывают дверь
    for (DoorOpenSource s : {DoorOpenSource::AutoKick, DoorOpenSource::Punch, DoorOpenSource::Push, DoorOpenSource::Ram}) {
        auto o = mevr::DoorPunchPolicy(In(false, false, s));
        CHECK(o.openAllowed);
        CHECK(o.kickAllowed);
    }
    auto none = mevr::DoorPunchPolicy(In(false, false, DoorOpenSource::None));
    CHECK(!none.openAllowed);
    CHECK(none.kickAllowed);  // punchOnly=false: автопинок разрешён
}

TEST(door_policy_punch_only_blocks_auto_kick_allows_hand) {
    {
        auto o = mevr::DoorPunchPolicy(In(true, false, DoorOpenSource::AutoKick));
        CHECK(!o.kickAllowed);
        CHECK(!o.openAllowed);
    }
    for (DoorOpenSource s : {DoorOpenSource::Punch, DoorOpenSource::Push, DoorOpenSource::Ram}) {
        auto o = mevr::DoorPunchPolicy(In(true, false, s));
        CHECK(o.openAllowed);
        CHECK(!o.kickAllowed);
    }
    auto none = mevr::DoorPunchPolicy(In(true, false, DoorOpenSource::None));
    CHECK(!none.openAllowed);
    CHECK(!none.kickAllowed);  // punchOnly=true: автопинок запрещён
}

TEST(door_policy_never_touches_glass) {
    for (DoorOpenSource s : {DoorOpenSource::AutoKick, DoorOpenSource::Punch, DoorOpenSource::Push, DoorOpenSource::Ram}) {
        auto o = mevr::DoorPunchPolicy(In(false, true, s));
        CHECK(!o.openAllowed);
        CHECK(o.kickAllowed);  // !punchOnly
    }
    for (DoorOpenSource s : {DoorOpenSource::AutoKick, DoorOpenSource::Punch, DoorOpenSource::Push, DoorOpenSource::Ram}) {
        auto o = mevr::DoorPunchPolicy(In(true, true, s));
        CHECK(!o.openAllowed);
        CHECK(!o.kickAllowed);  // !punchOnly == false
    }
}
