#include "harness.hpp"
#include "../core/swing_model.hpp"
namespace {
mevr::SwingIn In(double bodyVel=0,bool grip=true,mevr::SwingMode m=mevr::SwingMode::Pendulum){mevr::SwingIn i;i.dt=1.0/72;i.bodyVel=bodyVel;i.grip=grip;i.mode=m;return i;}
double Amp(mevr::SwingModel& s,int ticks,double v=0){double mx=0;for(int k=0;k<ticks;++k){auto o=s.Step(In(v));mx=std::max(mx,std::fabs(o.theta));}return mx;}
}
TEST(swing_pendulum_period_matches_length_and_energy_decays) {
    mevr::SwingParams p;p.damping=0;mevr::SwingModel s(p);s.Begin(5.0);   // свободное качание без затухания
    int crossings=0;double prev=s.theta();double tFirst=-1,tLast=-1;
    for(int k=0;k<72*12;++k){auto o=s.Step(In(0));if(prev<0&&o.theta>=0){++crossings;if(tFirst<0)tFirst=k/72.0;tLast=k/72.0;}prev=o.theta;}
    CHECK(crossings>=4);const double T=(tLast-tFirst)/(crossings-1);CHECK(T>1.9&&T<2.4);   // T=2π√(L/g)≈1.95 с (+нелинейность на большом размахе)
    mevr::SwingModel d;d.Begin(5.0);const double a0=Amp(d,72*2),a1=Amp(d,72*2);for(int k=0;k<72*20;++k)d.Step(In(0));const double a2=Amp(d,72*2);CHECK(a2<a0);CHECK(a1<=a0+1e-9);
}
TEST(swing_pumping_in_phase_grows_and_out_of_phase_does_not) {
    mevr::SwingModel a;a.Begin(2.0);double amp0=Amp(a,72*2);
    // подкачка: скорость корпуса вдоль размаха знаком скорости маятника
    for(int k=0;k<72*8;++k){auto o=a.Step(In(0));(void)o;}
    mevr::SwingModel b;b.Begin(2.0);double last=0;for(int k=0;k<72*10;++k){auto o=b.Step(In(last>0?1.0:-1.0));last=o.omega;}
    double ampB=Amp(b,72*2,0.0);CHECK(ampB>amp0*1.2);CHECK(ampB<=1.35+1e-9);                            // в такт — растёт, но не выше предела
    mevr::SwingModel c;c.Begin(2.0);last=0;for(int k=0;k<72*10;++k){auto o=c.Step(In(last>0?-1.0:1.0));last=o.omega;}
    CHECK(Amp(c,72*2,0.0)<ampB);                                                                       // против фазы — не раскачка
}
TEST(swing_release_gives_tangential_velocity_forward_at_bottom_and_none_without_swing) {
    mevr::SwingModel s;s.Begin(5.0);double rel=0;mevr::SwingOut o;
    for(int k=0;k<72*3&&!o.released;++k){o=s.Step(In(0));if(k>10&&std::fabs(s.theta())<0.12&&o.omega>0.5)o=s.Step(In(0,false));}
    CHECK(o.released);CHECK(o.relAlong>1.5);CHECK(o.relUp>=0);CHECK(!s.hanging());rel=o.relAlong;(void)rel;
    mevr::SwingModel z;z.Begin(0.0);auto q=z.Step(In(0,false));CHECK(q.released);CHECK(q.relAlong>4.5&&q.relAlong<6.5);CHECK(q.relUp>=0);   // как JumpOff в ME: ~6 м/с вперёд независимо от раскачки
    mevr::SwingModel e;CHECK(!e.Step(In(0)).hanging);                                                      // без Begin ничего не делает
}
TEST(swing_throw_mode_lunge_launches_forward_up_with_cooldown_and_no_pumping) {
    mevr::SwingModel s;s.Begin(1.0);mevr::SwingModel early;early.Begin(1.0);CHECK(!early.Step(In(3.0,true,mevr::SwingMode::Throw)).released);   // сразу после хвата рывок не бросает
    for(int k=0;k<30;++k)s.Step(In(0,true,mevr::SwingMode::Throw));
    auto n=s.Step(In(0.5,true,mevr::SwingMode::Throw));CHECK(!n.released);                                // слабое движение — не бросок
    auto t=s.Step(In(2.0,true,mevr::SwingMode::Throw));CHECK(t.released);CHECK(t.thrown);CHECK(t.relAlong>5.0);CHECK(t.relUp>2.0);
    mevr::SwingModel p;p.Begin(1.0);double a=0;for(int k=0;k<72*6;++k){auto o=p.Step(In(0.8,true,mevr::SwingMode::Throw));a=std::max(a,std::fabs(o.theta));if(o.released)break;}
    mevr::SwingModel q;q.Begin(2.0);double amax=0;for(int k=0;k<72*6;++k){auto o=q.Step(In(0.5,true,mevr::SwingMode::Throw));amax=std::max(amax,std::fabs(o.theta));}
    CHECK(amax<0.95);                                                                                      // слабое движение в Throw не раскачивает
    (void)a;
}
TEST(swing_throw_mode_grip_release_right_after_thrust_launches_like_a_throw_but_idle_release_does_not) {
    mevr::SwingModel s;s.Begin(1.0);for(int k=0;k<30;++k)s.Step(In(0,true,mevr::SwingMode::Throw));
    s.Step(In(0.9,true,mevr::SwingMode::Throw));auto r=s.Step(In(0,false,mevr::SwingMode::Throw));                  // рывок слабее порога броска, но грип отпущен сразу
    CHECK(r.released);CHECK(r.thrown);CHECK(r.relAlong>5.5);CHECK(r.relUp>3.0);
    mevr::SwingModel z;z.Begin(1.0);for(int k=0;k<60;++k)z.Step(In(0,true,mevr::SwingMode::Throw));
    auto q=z.Step(In(0,false,mevr::SwingMode::Throw));CHECK(q.released);CHECK(!q.thrown);CHECK(q.relAlong<7.0);       // без рывка — обычный сход (~6 м/с)
}
