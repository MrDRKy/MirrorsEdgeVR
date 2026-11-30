#include "harness.hpp"
#include "../core/vault_kick.hpp"
namespace {
// игрок (-3900,-6308) смотрит на -X, цель в 6 м впереди; прыжок с разбега 6 м/с
mevr::VaultKickIn In(){mevr::VaultKickIn i;i.dt=1.0/72;i.stage=i.targetKnown=true;i.pawn[0]=-3900;i.pawn[1]=-6308;i.pawn[2]=4327;
    i.target[0]=-4500;i.target[1]=-6308;i.target[2]=4327;i.targetR=34;i.headFwd[0]=-1;i.headFwd[1]=0;i.airborne=false;return i;}
}
TEST(vault_kick_fires_when_jump_with_speed_then_closing_on_target_airborne) {
    mevr::VaultKick k;auto i=In();i.jumped=true;i.jumpSpeed=6;i.airborne=true;CHECK(!k.Step(i).fire);
    i.jumped=false;i.pawn[0]=-4100;CHECK(!k.Step(i).fire);          // ещё далеко (4 м)
    i.pawn[0]=-4300;auto o=k.Step(i);CHECK(o.fire);                  // 2 м до центра, 1.66 до капсулы
    CHECK(!k.Step(i).fire);                                          // один раз
}
TEST(vault_kick_needs_stage_speed_facing_and_range) {
    {mevr::VaultKick k;auto i=In();i.stage=false;i.jumped=true;i.jumpSpeed=6;i.airborne=true;k.Step(i);i.jumped=false;i.pawn[0]=-4300;CHECK(!k.Step(i).fire);}
    {mevr::VaultKick k;auto i=In();i.jumped=true;i.jumpSpeed=2;i.airborne=true;k.Step(i);i.jumped=false;i.pawn[0]=-4300;CHECK(!k.Step(i).fire);}   // слабый прыжок
    {mevr::VaultKick k;auto i=In();i.jumped=true;i.jumpSpeed=6;i.airborne=true;i.headFwd[0]=1;k.Step(i);i.jumped=false;i.pawn[0]=-4300;CHECK(!k.Step(i).fire);}  // спиной
    {mevr::VaultKick k;auto i=In();i.target[0]=-6000;i.jumped=true;i.jumpSpeed=6;i.airborne=true;k.Step(i);i.jumped=false;i.pawn[0]=-4300;CHECK(!k.Step(i).fire);} // цель слишком далеко для арма
    {mevr::VaultKick k;auto i=In();i.jumped=true;i.jumpSpeed=6;i.airborne=true;k.Step(i);i.jumped=false;for(int n=0;n<130;++n)k.Step(i);i.pawn[0]=-4300;CHECK(!k.Step(i).fire);}  // окно 1.5 с истекло
}
TEST(vault_kick_also_fires_while_tucked_on_ground_after_vault_landing) {
    mevr::VaultKick k;auto i=In();i.jumped=true;i.jumpSpeed=6;i.airborne=true;k.Step(i);
    i.jumped=false;i.airborne=false;i.pawn[0]=-4300;CHECK(k.Step(i).fire);   // приземлились у цели в окне
}
