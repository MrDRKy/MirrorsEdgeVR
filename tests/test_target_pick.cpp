#include "harness.hpp"
#include "../core/target_pick.hpp"
TEST(target_pick_prefers_enemy_in_front_over_nearer_enemy_behind) {
    const double pawn[3]={0,0,0},fwd[2]={-1,0};
    const double c[2][3]={{300,0,0},{-500,0,0}};   // сзади в 3 м, спереди в 5 м
    CHECK(mevr::PickTarget(c,2,pawn,fwd)==1);
}
TEST(target_pick_takes_nearest_when_both_in_front_and_handles_empty_or_far) {
    const double pawn[3]={0,0,0},fwd[2]={-1,0};
    const double c[2][3]={{-800,0,0},{-300,50,0}};
    CHECK(mevr::PickTarget(c,2,pawn,fwd)==1);
    CHECK(mevr::PickTarget(c,0,pawn,fwd)==-1);
    const double far[1][3]={{-2000,0,0}};CHECK(mevr::PickTarget(far,1,pawn,fwd)==-1);   // дальше 15 м
    const double bad[1][3]={{std::nan(""),0,0}};CHECK(mevr::PickTarget(bad,1,pawn,fwd)==-1);
}
