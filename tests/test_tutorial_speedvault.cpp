#include "harness.hpp"
#include "../core/tutorial_speedvault.hpp"
namespace {
mevr::SpeedVaultIn In(){mevr::SpeedVaultIn i;i.dt=1.0/72;i.stage=true;return i;}
bool Run(mevr::SpeedVaultCredit& c,double jumpV,double wait,bool grab,bool touch=false,bool air=true,bool tuck=true,bool stage=true){
    auto j=In();j.jumped=true;j.jumpSpeed=jumpV;j.stage=stage;bool fired=c.Step(j);
    for(double t=0;t<wait;t+=1.0/72){auto i=In();i.stage=stage;fired|=c.Step(i);}
    auto e=In();e.stage=stage;e.grabbed=grab;e.cp38Touch=touch;e.airborne=air;e.tucked=tuck;return fired|c.Step(e);
}
}
TEST(speedvault_fast_jump_then_grab_or_cp38_touch_credits_once) {
    mevr::SpeedVaultCredit c;CHECK(Run(c,7.0,0.38,true));
    CHECK(!c.Step(In()));   // второй раз за тот же прыжок не засчитывается
    mevr::SpeedVaultCredit d;CHECK(Run(d,6.9,0.2,false,true));
    mevr::SpeedVaultCredit t;CHECK(Run(t,5.0,0.9,true));   // граница порога и окна
}
TEST(speedvault_rejects_slow_late_wrong_stage_and_unsupported_touch) {
    mevr::SpeedVaultCredit a;CHECK(!Run(a,4.9,0.2,true));
    mevr::SpeedVaultCredit b;CHECK(!Run(b,7.0,1.2,true));   // окно 1 с истекло
    mevr::SpeedVaultCredit c;CHECK(!Run(c,7.0,0.2,true,false,true,true,false));   // не этап SpeedVault
    mevr::SpeedVaultCredit d;CHECK(!Run(d,7.0,0.2,false,true,false,true));   // касание CP38 не в воздухе
    mevr::SpeedVaultCredit e;CHECK(!Run(e,7.0,0.2,false,true,true,false));   // без поджатых ног
    mevr::SpeedVaultCredit f;CHECK(!Run(f,7.0,0.2,false));   // ни хвата, ни касания
    mevr::SpeedVaultCredit g;{auto i=In();i.grabbed=true;CHECK(!g.Step(i));}   // хват без прыжка с разбега
}
TEST(speedvault_new_jump_rearms_and_stage_exit_disarms) {
    mevr::SpeedVaultCredit c;CHECK(!Run(c,3.0,0.1,true));CHECK(Run(c,7.0,0.3,true));
    mevr::SpeedVaultCredit d;auto j=In();j.jumped=true;j.jumpSpeed=7;d.Step(j);auto s=In();s.stage=false;d.Step(s);
    auto g=In();g.grabbed=true;CHECK(!d.Step(g));
}
