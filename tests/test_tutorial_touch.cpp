#include "harness.hpp"
#include "../core/tutorial_touch.hpp"
namespace {
mevr::TutorialTouchEvidence Slide(){mevr::TutorialTouchEvidence e;e.valid=e.sameThread=e.ownTouch=e.expectedCheckpoint=e.active=e.grounded=e.sliding=true;e.now=1000;e.stamp=1000;e.challenge=2;e.move=1;e.physics=4;return e;}
}
TEST(tutorial_touch_seven_recorded_slides_reach_original_criteria_then_restore) {
    const unsigned seq[]={905,990,1057,1130,1198,1431,1480};
    for(auto sample:seq){(void)sample;auto e=Slide();uint8_t state=1;int calls=0;
        auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
        const auto lease=mevr::BeginTutorialMove(mevr::TutorialTouchMove(e),read,write);
        ++calls;const bool originalAccepts=(state==15||state==16);
        mevr::EndTutorialMove(lease,true,read,write);
        CHECK(originalAccepts);CHECK(state==1);CHECK(calls==1);
    }
}
TEST(tutorial_touch_rejects_false_stale_wrong_owner_and_non_slide) {
    auto e=Slide();CHECK(mevr::TutorialTouchMove(e)==16);
    for(int i=0;i<13;++i){e=Slide();switch(i){
        case 0:e.valid=false;break;case 1:e.sameThread=false;break;case 2:e.ownTouch=false;break;
        case 3:e.expectedCheckpoint=false;break;case 4:e.active=false;break;case 5:e.grounded=false;break;
        case 6:e.sliding=false;break;case 7:e.stamp=899;break;case 8:e.stamp=1001;break;
        case 9:e.challenge=1;break;case 10:e.move=16;break;case 11:e.physics=1;break;case 12:e.stamp=0;break;
    }CHECK(mevr::TutorialTouchMove(e)==0);}
    e=Slide();e.stamp=900;CHECK(mevr::TutorialTouchMove(e)==16);
}
TEST(tutorial_touch_lease_does_not_clobber_native_changes_or_new_identity) {
    for(int why=0;why<4;++why){uint8_t state=1;
        auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
        auto lease=mevr::BeginTutorialMove(16,read,write);CHECK(state==16);
        if(why==0)state=3;if(why==1)state=1;
        if(why==3){auto nested=mevr::BeginTutorialMove(16,read,write);CHECK(!nested.written);mevr::EndTutorialMove(nested,true,read,write);CHECK(state==16);}
        mevr::EndTutorialMove(lease,why!=2,read,write);
        CHECK(state==(why==0?3:why==2?16:1));
    }
}
namespace {
mevr::TutorialTouchEvidence Vault(){mevr::TutorialTouchEvidence e;e.valid=e.sameThread=e.ownTouch=e.expectedCheckpoint=e.active=e.vaulting=true;e.grounded=false;e.now=1000;e.stamp=1000;e.challenge=6;e.move=1;e.physics=4;return e;}
}
TEST(tutorial_vault_fence_cp77_gets_vaultover_for_touch_then_restores) {
    auto e=Vault();CHECK(mevr::TutorialVaultMove(e)==9);
    uint8_t state=1;auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
    const auto lease=mevr::BeginTutorialMove(mevr::TutorialVaultMove(e),read,write);
    CHECK(state==9);mevr::EndTutorialMove(lease,true,read,write);CHECK(state==1);
}
TEST(tutorial_vault_rejects_walking_stale_wrong_stage_or_slide_stage) {
    for(int i=0;i<11;++i){auto e=Vault();switch(i){
        case 0:e.valid=false;break;case 1:e.sameThread=false;break;case 2:e.ownTouch=false;break;
        case 3:e.expectedCheckpoint=false;break;case 4:e.active=false;break;case 5:e.grounded=true;break;
        case 6:e.vaulting=false;break;case 7:e.stamp=899;break;case 8:e.challenge=2;break;case 9:e.move=9;break;case 10:e.stamp=0;break;
    }CHECK(mevr::TutorialVaultMove(e)==0);}
    auto s=Slide();CHECK(mevr::TutorialVaultMove(s)==0);   // подкат не даёт vault-зачёт
    auto v=Vault();CHECK(mevr::TutorialTouchMove(v)==0);   // перелаз не даёт slide-зачёт
}
namespace {
mevr::TutorialTouchEvidence Wall(){mevr::TutorialTouchEvidence e;e.valid=e.sameThread=e.ownTouch=e.expectedCheckpoint=e.active=e.wallRunning=true;e.grounded=false;e.now=1000;e.stamp=1000;e.challenge=8;e.move=1;e.physics=4;return e;}
}
TEST(tutorial_wallrun_cp63_gets_wallrunning_for_touch_then_restores) {
    auto e=Wall();CHECK(mevr::TutorialWallRunMove(e,4)==4);
    uint8_t state=1;auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
    const auto lease=mevr::BeginTutorialMove(mevr::TutorialWallRunMove(e,4),read,write);
    CHECK(state==4);mevr::EndTutorialMove(lease,true,read,write);CHECK(state==1);
}
TEST(tutorial_wallrun_rejects_unresolved_enum_walking_stale_wrong_stage_or_other_modes) {
    CHECK(mevr::TutorialWallRunMove(Wall(),0)==0);   // номер из UEnum не определён — ничего не пишем
    for(int i=0;i<11;++i){auto e=Wall();switch(i){
        case 0:e.valid=false;break;case 1:e.sameThread=false;break;case 2:e.ownTouch=false;break;
        case 3:e.expectedCheckpoint=false;break;case 4:e.active=false;break;case 5:e.grounded=true;break;
        case 6:e.wallRunning=false;break;case 7:e.stamp=899;break;case 8:e.challenge=6;break;case 9:e.move=4;break;case 10:e.stamp=0;break;
    }CHECK(mevr::TutorialWallRunMove(e,4)==0);}
    CHECK(mevr::TutorialWallRunMove(Vault(),4)==0);CHECK(mevr::TutorialVaultMove(Wall())==0);CHECK(mevr::TutorialTouchMove(Wall())==0);
}
namespace {
mevr::TutorialTouchEvidence Swg(){mevr::TutorialTouchEvidence e;e.valid=e.sameThread=e.ownTouch=e.expectedCheckpoint=e.active=e.swinging=true;e.grounded=false;e.now=1000;e.stamp=1000;e.challenge=35;e.move=1;e.physics=4;return e;}
}
TEST(tutorial_swing_cp134_gets_move_swing_for_touch_then_restores_and_rejects_other_states) {
    auto e=Swg();CHECK(mevr::TutorialSwingMove(e,60)==60);
    uint8_t state=1;auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
    const auto lease=mevr::BeginTutorialMove(mevr::TutorialSwingMove(e,60),read,write);
    CHECK(state==60);mevr::EndTutorialMove(lease,true,read,write);CHECK(state==1);
    CHECK(mevr::TutorialSwingMove(Swg(),0)==0);
    for(int i=0;i<11;++i){auto x=Swg();switch(i){
        case 0:x.valid=false;break;case 1:x.sameThread=false;break;case 2:x.ownTouch=false;break;case 3:x.expectedCheckpoint=false;break;case 4:x.active=false;break;
        case 5:x.grounded=true;break;case 6:x.swinging=false;break;case 7:x.stamp=899;break;case 8:x.challenge=8;break;case 9:x.move=4;break;case 10:x.stamp=0;break;
    }CHECK(mevr::TutorialSwingMove(x,60)==0);}
    CHECK(mevr::TutorialWallRunMove(Swg(),4)==0);CHECK(mevr::TutorialSwingMove(Wall(),60)==0);
}
namespace {
mevr::TutorialTouchEvidence Clb(int ch){mevr::TutorialTouchEvidence e;e.valid=e.sameThread=e.ownTouch=e.expectedCheckpoint=e.active=e.climbing=true;e.grounded=false;e.now=1000;e.stamp=1000;e.challenge=uint8_t(ch);e.move=1;e.physics=4;return e;}
}
TEST(tutorial_climb_cp127_and_cp89_get_move_climb_then_restore_and_reject_other_states) {
    for(int ch:{12,35}){auto e=Clb(ch);CHECK(mevr::TutorialClimbMove(e,21)==21);
        uint8_t state=1;auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
        const auto lease=mevr::BeginTutorialMove(mevr::TutorialClimbMove(e,21),read,write);CHECK(state==21);mevr::EndTutorialMove(lease,true,read,write);CHECK(state==1);}
    CHECK(mevr::TutorialClimbMove(Clb(12),0)==0);CHECK(mevr::TutorialClimbMove(Clb(8),21)==0);
    for(int i=0;i<9;++i){auto x=Clb(12);switch(i){case 0:x.valid=false;break;case 1:x.sameThread=false;break;case 2:x.ownTouch=false;break;case 3:x.expectedCheckpoint=false;break;case 4:x.active=false;break;
        case 5:x.grounded=true;break;case 6:x.climbing=false;break;case 7:x.stamp=899;break;case 8:x.move=4;break;}CHECK(mevr::TutorialClimbMove(x,21)==0);}
}
namespace {
mevr::TutorialTouchEvidence Zp(){mevr::TutorialTouchEvidence e;e.valid=e.sameThread=e.ownTouch=e.expectedCheckpoint=e.active=e.zipping=true;e.grounded=false;e.now=1000;e.stamp=1000;e.challenge=18;e.move=1;e.physics=4;return e;}
}
TEST(tutorial_zipline_cp159_gets_move_zipline_then_restores_and_rejects_other_states) {
    auto e=Zp();CHECK(mevr::TutorialZipMove(e,28)==28);
    uint8_t state=1;auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
    const auto lease=mevr::BeginTutorialMove(mevr::TutorialZipMove(e,28),read,write);CHECK(state==28);mevr::EndTutorialMove(lease,true,read,write);CHECK(state==1);
    CHECK(mevr::TutorialZipMove(Zp(),0)==0);
    for(int i=0;i<10;++i){auto x=Zp();switch(i){case 0:x.valid=false;break;case 1:x.sameThread=false;break;case 2:x.ownTouch=false;break;case 3:x.expectedCheckpoint=false;break;case 4:x.active=false;break;
        case 5:x.grounded=true;break;case 6:x.zipping=false;break;case 7:x.stamp=899;break;case 8:x.challenge=8;break;case 9:x.move=4;break;}CHECK(mevr::TutorialZipMove(x,28)==0);}
    for(int ch:{2,3,12,18,19,23}){auto x=Zp();x.challenge=uint8_t(ch);CHECK(mevr::TutorialZipMove(x,28)==28);}
}
TEST(tutorial_turn180_grabbing_credit_uses_grab_move_only_on_challenge_15) {
    auto e=Clb(15);CHECK(mevr::TutorialClimbMove(e,21,3)==3);CHECK(mevr::TutorialClimbMove(e,21,0)==0);CHECK(mevr::TutorialClimbMove(Clb(12),21,3)==21);CHECK(mevr::TutorialClimbMove(Clb(8),21,3)==0);
    uint8_t state=1;auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
    const auto lease=mevr::BeginTutorialMove(mevr::TutorialClimbMove(e,21,3),read,write);CHECK(state==3);mevr::EndTutorialMove(lease,true,read,write);CHECK(state==1);
}
TEST(tutorial_coil_credit_uses_coil_move_only_on_challenge_37) {
    auto e=Clb(37);CHECK(mevr::TutorialClimbMove(e,21,3,61)==61);CHECK(mevr::TutorialClimbMove(e,21,3,0)==0);CHECK(mevr::TutorialClimbMove(Clb(15),21,3,61)==3);CHECK(mevr::TutorialClimbMove(Clb(8),21,3,61)==0);
}
namespace {
mevr::TutorialTouchEvidence Ldg(){mevr::TutorialTouchEvidence e;e.valid=e.sameThread=e.ownTouch=e.expectedCheckpoint=e.active=e.ledging=e.grounded=true;e.now=1000;e.stamp=1000;e.challenge=34;e.move=1;e.physics=4;return e;}
}
TEST(tutorial_ledgewalk_cp21_gets_move_ledgewalk_on_ground_then_restores_and_rejects_other_states) {
    auto e=Ldg();CHECK(mevr::TutorialLedgeMove(e,30)==30);
    uint8_t state=1;auto read=[&](uint8_t& v){v=state;return true;};auto write=[&](uint8_t v){state=v;return true;};
    const auto lease=mevr::BeginTutorialMove(mevr::TutorialLedgeMove(e,30),read,write);CHECK(state==30);mevr::EndTutorialMove(lease,true,read,write);CHECK(state==1);
    CHECK(mevr::TutorialLedgeMove(Ldg(),0)==0);
    for(int i=0;i<10;++i){auto x=Ldg();switch(i){case 0:x.valid=false;break;case 1:x.sameThread=false;break;case 2:x.ownTouch=false;break;case 3:x.expectedCheckpoint=false;break;case 4:x.active=false;break;
        case 5:x.grounded=false;break;case 6:x.ledging=false;break;case 7:x.stamp=899;break;case 8:x.challenge=2;break;case 9:x.move=4;break;}CHECK(mevr::TutorialLedgeMove(x,30)==0);}
}
TEST(tutorial_fall_move_only_in_air_on_roll_landing_stage) {
    mevr::TutorialTouchEvidence e;e.valid=e.sameThread=e.ownTouch=e.active=true;e.grounded=false;e.now=100;e.stamp=50;e.challenge=23;e.move=1;e.physics=4;
    CHECK(mevr::TutorialFallMove(e,2)==2);CHECK(mevr::TutorialFallMove(e,0)==0);
    auto g=e;g.grounded=true;CHECK(mevr::TutorialFallMove(g,2)==0);
    auto c=e;c.challenge=19;CHECK(mevr::TutorialFallMove(c,2)==0);
    auto o=e;o.now=500;CHECK(mevr::TutorialFallMove(o,2)==0);   // метка устарела
}
