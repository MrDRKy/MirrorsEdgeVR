#include "harness.hpp"
#include "../core/balance_assist.hpp"
#include "../core/balance_rail.hpp"
#include "../core/view_roll.hpp"
namespace {
mevr::BalanceIn In(){mevr::BalanceIn i;i.active=true;return i;}
}
TEST(balance_assist_control_follows_lateral_shift_from_entry_pose) {
    mevr::BalanceAssist a;auto i=In();i.headLat=0.07;i.handLat=-0.2;auto o=a.Step(i);CHECK(o.control==0);   // поза входа запомнена, даже смещённая
    i.headLat+=0.15;o=a.Step(i);CHECK(o.control>0.9);                                                      // голова на +n
    i.headLat=0.07;i.handLat=-0.2-0.25;o=a.Step(i);CHECK(o.control<-0.9);                                  // кисти на −n
    mevr::BalanceAssist z;i=In();z.Step(i);i.headLat=0.004;CHECK(z.Step(i).control==0);                      // мёртвая зона
    i.headLat=9;CHECK(a.Step(i).control<=1.0);
    mevr::BalanceAssist b;i=In();b.Step(i);i.fallen=true;i.headLat=0.3;CHECK(b.Step(i).control==0);
}
TEST(balance_assist_raising_hand_on_falling_side_corrects_and_symmetric_spread_does_nothing) {
    mevr::BalanceAssist a;auto i=In();a.Step(i);i.handTilt=0.4;CHECK(a.Step(i).control<-0.9);          // рука на стороне +n выше → против заваливания в +n
    mevr::BalanceAssist b;i=In();b.Step(i);i.handTilt=-0.4;CHECK(b.Step(i).control>0.9);              // ниже → усиливает
    mevr::BalanceAssist c;i=In();c.Step(i);i.handLat=0;i.handTilt=0;CHECK(c.Step(i).control==0);       // симметричное разведение рук: ничего
    mevr::BalanceAssist d;i=In();i.handTilt=0.3;d.Step(i);CHECK(d.Step(i).control==0);                 // поза входа с наклоном рук — это ноль
    mevr::BalanceAssist e;i=In();e.Step(i);i.handTilt=0.2;i.handsOk=false;CHECK(e.Step(i).control==0); // кисти потеряны — нет жеста
}
TEST(balance_assist_roll_follows_bf_and_view_side_shakes_and_relaxes) {
    mevr::BalanceAssist a;auto i=In();i.bf=0.5;for(int k=0;k<60;++k)a.Step(i);auto o=a.Step(i);CHECK(o.rollRad>0.03&&o.rollRad<0.07);
    mevr::BalanceAssist n;i=In();i.bf=0.5;i.rollSign=-1;for(int k=0;k<60;++k)n.Step(i);CHECK(n.Step(i).rollRad<-0.03);   // +n слева от взгляда — крен влево
    mevr::BalanceAssist s;i=In();i.bf=1.0;i.danger=true;double mn=9,mx=-9;for(int k=0;k<144;++k){o=s.Step(i);if(k>40){mn=std::min(mn,o.rollRad);mx=std::max(mx,o.rollRad);}}
    CHECK(mx-mn>0.005);CHECK(mn>0.1);
    i.active=false;for(int k=0;k<144;++k)o=s.Step(i);CHECK(std::fabs(o.rollRad)<0.005);
}
TEST(balance_assist_haptics_side_depends_on_view_and_pulses_in_danger) {
    mevr::BalanceAssist a;auto i=In();i.bf=0.8;bool r=false,l=false;for(int k=0;k<40;++k){auto o=a.Step(i);if(o.hapticNow){r|=o.haptic[1]>0;l|=o.haptic[0]>0;}}CHECK(r);CHECK(!l);
    mevr::BalanceAssist b;i=In();i.bf=0.8;i.rollSign=-1;bool l2=false;for(int k=0;k<40;++k){auto o=b.Step(i);l2|=o.hapticNow&&o.haptic[0]>0;}CHECK(l2);
    mevr::BalanceAssist q;i=In();i.bf=0.1;bool any=false;for(int k=0;k<40;++k)any|=q.Step(i).hapticNow;CHECK(!any);
    mevr::BalanceAssist d;i=In();i.bf=1;i.danger=true;int on=0;for(int k=0;k<144;++k){auto o=d.Step(i);if(o.hapticNow)++on;}CHECK(on>3);
}
TEST(balance_rail_geometry_matches_logged_beam) {
    mevr::BalanceRail r;r.Set(-63.577,57.28,0.2818,0.9595,-0.3,11.8,42.73);
    CHECK(r.Inside(-63.0,57.5,42.73));CHECK(!r.Inside(-63.0,57.5,42.25));CHECK(!r.Inside(-90,200,42.73));CHECK(!r.Inside(-50,57,42.73));   // выше/ниже, вне, сбоку
    CHECK(std::fabs(r.Along(-63.577+0.2818*3,57.28+0.9595*3)-3)<1e-3);
    CHECK(r.Lat(r.px+r.nx*0.2,r.pz+r.nz*0.2)>0.19);CHECK(r.nx<0);          // +n — в сторону −x Traversal (= −Y UE, вправо по ходу к −X UE)
    mevr::BalanceRail u;CHECK(!u.Inside(0,0,0));
}
TEST(balance_model_matches_native_log_behaviour) {
    mevr::BalanceModel m;for(int k=0;k<72;++k)m.Step(1.0/72,0,1);CHECK(m.bf()>0.35&&m.bf()<0.6);      // без управления на полной скорости уходит в +n, но медленнее нативного (там >0.6 за 1 с)
    m.Reset();for(int k=0;k<72;++k)m.Step(1.0/72,-0.15,1);CHECK(std::fabs(m.bf())<0.2);             // лёгкий контр-наклон держит
    mevr::BalanceModel f;int k=0;for(;k<72*6&&!f.fell();++k)f.Step(1.0/72,0,1);CHECK(f.fell());CHECK(k>72*2&&k<72*4);   // падение через ~2.5 с (было ~1.8)
       // падение за разумное время
    mevr::BalanceModel g;for(int j=0;j<150;++j)g.Step(1.0/72,0,1);CHECK(g.danger());for(int j=0;j<20;++j)g.Step(1.0/72,-1,1);CHECK(!g.danger());CHECK(!g.fell());   // выправили до 0.8 с
    mevr::BalanceModel h;for(int j=0;j<72*3;++j)h.Step(1.0/72,0,0);CHECK(std::fabs(h.bf())<1e-9);  // стоя на месте дрейфа нет
}
TEST(view_roll_tilts_up_toward_right_around_horizontal_gaze_for_both_handedness) {
    for(int hand=0;hand<2;++hand){
        mevr::EyeFrame f;f.fwd={1,0,0.3f};f.up={-0.3f,0,1};f.right={0,hand?-1.f:1.f,0};
        auto g=f;CHECK(mevr::ApplyViewRoll(&g,0.1));
        CHECK((g.up.x*f.right.x+g.up.y*f.right.y+g.up.z*f.right.z)>0.05);
        CHECK((g.fwd.x*f.fwd.x+g.fwd.y*f.fwd.y+g.fwd.z*f.fwd.z)>0.9);
        auto h=f;mevr::ApplyViewRoll(&h,-0.1);CHECK((h.up.x*f.right.x+h.up.y*f.right.y+h.up.z*f.right.z)<-0.05);
    }
    mevr::EyeFrame v;v.fwd={0,0,1};v.up={1,0,0};v.right={0,1,0};CHECK(!mevr::ApplyViewRoll(&v,0.1));
    mevr::EyeFrame z;z.fwd={1,0,0};z.up={0,0,1};z.right={0,1,0};CHECK(mevr::ApplyViewRoll(&z,0));CHECK(z.up.z==1);
}
