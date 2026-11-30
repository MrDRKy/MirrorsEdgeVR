#include "harness.hpp"
#include "../core/session_record.hpp"
#include "../host/session_recorder.hpp"
#include <chrono>
#include <fstream>
#include <limits>
using namespace mevr;
static SessionRow Row(uint64_t ms){SessionRow r;r.t_ms=ms;r.input.time=ms/1000.;r.input.head_tracked=r.input.hands_tracked=r.input.gameplay=true;r.input.head.p={0,1.7f,0};r.input.hand[0].p={-.25f,1.2f,-.3f};r.input.hand[1].p={.25f,1.2f,-.3f};return r;}
TEST(session_replay_matches_host_jump_scale_for_normal_and_airborne){
    int mismatches=0;
    for(unsigned scripted : {0u,16u})for(int speed=1;speed<=80;++speed){
        GestureBridge live;SessionReplay replay;
        for(int k=0;k<160;++k){
            auto r=Row(k*1000/72);r.scripted=scripted;
            float y=k<72?0:k<86?(k-72)*speed/720.f:14*speed/720.f;
            r.input.hand[0].p.y+=y;r.input.hand[1].p.y+=y;
            live.SetJumpScale((scripted&16u)?0.8f:1.1f);
            if(live.Update(r.input).jump!=replay.Apply(r).jump)++mismatches;
        }
    }
    CHECK(mismatches==0);
}
TEST(session_roundtrip_preserves_replay_inputs_and_rejects_bad_schema){
    auto a=Row(9007199254740993ULL);a.input.origin_gen=4294967297ULL;a.input.hand[0].p.x=NAN;a.buttons=0xffffffffu;a.trigger[1]=.12345679f;
    SessionRow b;CHECK(DecodeSessionRow(EncodeSessionRow(a),b));CHECK(b.t_ms==a.t_ms);CHECK(b.input.origin_gen==a.input.origin_gen);CHECK(std::isnan(b.input.hand[0].p.x));CHECK(b.buttons==a.buttons);CHECK(b.trigger[1]==a.trigger[1]);
    CHECK(!DecodeSessionRow("99,broken",b));CHECK(!DecodeSessionRow(EncodeSessionRow(a)+",extra",b));
    auto encoded=EncodeSessionRow(a);CHECK(!DecodeSessionRow(encoded.substr(0,encoded.rfind(',')),b));
}
TEST(session_synthetic_recording_replays_exactly_one_real_swing){
    SessionReplay replay;int jumps=0,decoded=0;
    for(int k=0;k<160;++k){auto a=Row(uint64_t(k*1000/72));float y=k<72?0:k<86?float((k-72)*.055):.715f;a.input.hand[0].p.y+=y;a.input.hand[1].p.y+=y;
        SessionRow b;if(!DecodeSessionRow(EncodeSessionRow(a),b))continue;++decoded;if(replay.Apply(b).jump)++jumps;}
    CHECK(decoded==160);CHECK(jumps==1);
}
TEST(session_files_are_bounded_rotated_and_foreign_files_preserved){
    namespace fs=std::filesystem;auto dir=fs::temp_directory_path()/("mevr-session-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));fs::create_directories(dir);
    {std::ofstream f(dir/"foreign.txt");f<<"keep";}
    {std::ofstream f(dir/"session_20000101_000000_000_1_000000.csv");f<<"foreign header\nkeep";}
    SessionRecorder recorder;const auto row=Row(1000);size_t cap=SessionHeader().size()+EncodeSessionRow(row).size()+2;
    CHECK(recorder.Init(dir,"session_20261017_012345_678_1234",cap,3));for(int k=0;k<8;++k)CHECK(recorder.Write(row));CHECK(recorder.Close());
    int files=0;for(const auto& f:fs::directory_iterator(dir)){if(f.path().filename().string().rfind("session_20261017_",0)==0){++files;CHECK(fs::file_size(f.path())<=cap);std::ifstream s(f.path());std::string header;std::getline(s,header);CHECK(header==SessionHeader());}}
    CHECK(files==3);CHECK(fs::exists(dir/"foreign.txt"));
    CHECK(fs::exists(dir/"session_20000101_000000_000_1_000000.csv"));
    for(const auto& f:fs::directory_iterator(dir))fs::remove(f.path());fs::remove(dir);
}
TEST(session_replay_preserves_reset_disabled_and_duplicate_cancellation){
    GestureBridge live;SessionReplay replay;
    for(int k=0;k<250;++k){auto a=Row(k*1000/72);a.input.stick[1]=1;float z=.25f*std::sin(k/72.f*2*3.14159f*1.8f);a.input.hand[0].p.z+=z;a.input.hand[1].p.z-=z;
        a.gestures=k<90||k>100;a.reset=k==140;a.swing_run=k<180;
        if(a.reset)live.Reset();live.swing_run=a.swing_run;auto expected=a.gestures?live.Update(a.input):GestureBridgeOut{};
        SessionRow b;CHECK(DecodeSessionRow(EncodeSessionRow(a),b));auto got=replay.Apply(b);CHECK(got.jump==expected.jump);CHECK(got.jump_armed==expected.jump_armed);CHECK(got.blocked==expected.blocked);CHECK_NEAR(got.run_intensity,expected.run_intensity,1e-6);
        if(k==180){a.input.hands_tracked=false;expected=live.Update(a.input);CHECK(DecodeSessionRow(EncodeSessionRow(a),b));got=replay.Apply(b);CHECK(!got.jump);CHECK(got.blocked==expected.blocked);CHECK_NEAR(got.run_intensity,expected.run_intensity,1e-6);}
    }
}
TEST(session_existing_dangling_symlink_is_never_followed){
    namespace fs=std::filesystem;auto dir=fs::temp_directory_path()/("mevr-session-link-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));fs::create_directories(dir);
    const std::string stem="session_20261017_012345_678_1234";auto target=dir/"foreign.csv";auto link=dir/(stem+"_000000.csv");std::error_code ec;fs::create_symlink(target,link,ec);
    if(ec){std::printf("SKIP symlink fixture: %s\n",ec.message().c_str());fs::remove(dir);return;}
    SessionRecorder recorder;CHECK(recorder.Init(dir,stem));CHECK(recorder.Write(Row(1000)));recorder.Close();CHECK(!fs::exists(target));CHECK(fs::exists(dir/(stem+"_000001.csv")));
    for(const auto& f:fs::directory_iterator(dir))fs::remove(f.path());fs::remove(dir);
}
