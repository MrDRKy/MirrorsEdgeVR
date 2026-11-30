#include "harness.hpp"
#include "../core/tutorial_map.hpp"
#include <limits>
using namespace mevr;
namespace {
TutorialMapInput ActiveTutorial() { TutorialMapInput i; i.enabled=true;i.generation=1;return i; }
void One(const TutorialNotices& out,int move,int event=0) {
    CHECK(out.count==1);if(out.count!=1)return;
    CHECK(out.values[0].move==move && out.values[0].event==event);
}
}
TEST(tutorial_map_native_matrix_has_no_extra_notifications) {
    for(int which=0;which<11;++which) {
        TutorialMap map; auto i=ActiveTutorial();int move=0,event=0;
        switch(which) {
          case 0:i.events.jumped=true;move=11;event=11;break;
          case 1:i.events.jumped=i.events.hangJumped=true;move=13;event=11;break;
          case 2:i.events.jumped=i.events.wallKicked=true;move=23;event=11;break;
          case 3:i.events.jumped=i.events.wallJumped=true;move=12;event=11;break;
          case 4:i.events.slideBegan=i.sliding=true;move=16;break;
          case 5:i.events.rolled=true;move=91;event=1;break;
          case 6:i.events.tuckBegan=i.grounded=true;move=15;event=12;break;
          case 7:i.events.grabbed[0]=i.events.grabbed[1]=true;move=3;break;
          case 8:i.events.wallRunBegan=true;i.wallRight=false;move=5;break;
          case 9:i.events.wallRunBegan=i.wallRight=true;move=4;break;
          case 10:i.events.bounced=true;move=7;break;
        }
        One(map.Step(i,.02),move,event);
    }
}
TEST(tutorial_map_ground_crouch_suppression_and_roll_slide_exclusion) {
    TutorialMap map;auto i=ActiveTutorial();i.events.tuckBegan=true;
    CHECK(map.Step(i,.02).count==0);
    i.grounded=i.events.jumped=true;One(map.Step(i,.02),11,11);
    i.events.jumped=false;i.events.slideBegan=i.sliding=true;One(map.Step(i,.02),16);
    i.events.rolled=true;One(map.Step(i,.02),91,1);
}
TEST(tutorial_map_slide_repeats_once_per_quarter_second_until_end) {
    TutorialMap map;auto i=ActiveTutorial();i.events.slideBegan=i.sliding=true;
    One(map.Step(i,.0625),16);i.events.slideBegan=false;
    for(int tick=0;tick<3;++tick)CHECK(map.Step(i,.0625).count==0);
    One(map.Step(i,.0625),16);
    i.sliding=false;CHECK(map.Step(i,.0625).count==0);
    i.sliding=true;for(int tick=0;tick<8;++tick)CHECK(map.Step(i,.0625).count==0);
}
TEST(tutorial_map_cancelled_listener_and_generation_drop_old_repeat) {
    for(int cause=0;cause<3;++cause) {
        TutorialMap map;auto i=ActiveTutorial();i.events.slideBegan=i.sliding=true;map.Step(i,.0625);i.events.slideBegan=false;
        if(cause==0)i.enabled=false;else if(cause==1)i.generation=2;else map.Reset();
        CHECK(map.Step(i,.0625).count==0);
        i.enabled=true;
        for(int tick=0;tick<8;++tick)CHECK(map.Step(i,.0625).count==0);
    }
}
TEST(tutorial_map_invalid_time_cancels_events_and_timer) {
    for(double dt:{0.,-.1,.101,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        TutorialMap map;auto i=ActiveTutorial();i.events.slideBegan=i.sliding=true;map.Step(i,.02);
        i.events.slideBegan=false;i.events.jumped=true;CHECK(map.Step(i,dt).count==0);
        i.events.jumped=false;for(int tick=0;tick<8;++tick)CHECK(map.Step(i,.0625).count==0);
    }
}
TEST(tutorial_map_does_not_invent_landing_or_walking_or_zipline_progress) {
    TutorialMap map;auto i=ActiveTutorial();i.events.landed=i.grounded=true;
    CHECK(map.Step(i,.02).count==0);
}

TEST(TutorialMapCrouchOnGround) {
    TutorialMap map;auto i=ActiveTutorial();i.grounded=true;
    i.events.crouchBegan=true;One(map.Step(i,.02),15,12);
    i.events.crouchBegan=false;i.crouchRepTrack=true;i.tuckedGround=true;
    One(map.Step(i,.02),15,12);                                   // повтор при удержании приседа на нужной задаче
    for(int tick=0;tick<24;++tick)CHECK(map.Step(i,.02).count==0);   // пауза 0.5 с
    One(map.Step(i,.02),15,12);
    i.crouchRepTrack=false;for(int tick=0;tick<60;++tick)CHECK(map.Step(i,.02).count==0);   // не та задача — не повторяем
}
TEST(tutorial_map_crouch_entry_and_repeat_emit_once_per_step) {
    TutorialMap map;auto i=ActiveTutorial();i.grounded=true;i.crouchRepTrack=true;i.tuckedGround=true;i.events.crouchBegan=true;
    One(map.Step(i,.0625),15,12);
    i.events.crouchBegan=false;
    for(int tick=0;tick<7;++tick)CHECK(map.Step(i,.0625).count==0);
    One(map.Step(i,.0625),15,12);
}

TEST(TutorialMapWalkingAfterStand) {
    TutorialMap map;auto i=ActiveTutorial();i.grounded=true;i.walkTrack=true;
    i.events.tuckEnded=true;One(map.Step(i,.02),1);
    i.events.tuckEnded=false;i.events.landed=true;One(map.Step(i,.02),1);
    i.events.landed=false;CHECK(map.Step(i,.02).count==0);
    i.walkTrack=false;i.events.tuckEnded=true;CHECK(map.Step(i,.02).count==0);   // чужая задача — ход не шлём
}
