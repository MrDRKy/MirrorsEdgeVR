#include "harness.hpp"
#include "../core/barge_target_scan.hpp"
#include <cmath>
#include <vector>

namespace {
struct MockDoorObjects {
    struct Item { unsigned id; double x; bool eligible; };
    std::vector<Item> objects;
    bool withinBudget() const { return true; }
    unsigned collect(unsigned i) const { return objects[i].id; }
    mutable unsigned reads=0;
    bool position(unsigned i, unsigned id, double* out) const {
        ++reads;
        if(i>=objects.size() || objects[i].id!=id || !objects[i].eligible) return false;
        out[0]=objects[i].x; out[1]=0; out[2]=0; return true;
    }
};
}
TEST(barge_scan_budget_no_partial_and_current_position) {
    MockDoorObjects p{{{1,0,true},{2,100,true},{3,200,true},{4,300,true}}};
    mevr::BargeTargetScan s;
    auto r=s.Step(1,1,p.objects.size(),10.0,2,p); CHECK(!r.done); CHECK(!r.target);
    r=s.Step(1,1,p.objects.size(),10.0,2,p); CHECK(!r.done); CHECK(!r.target);
    r=s.Step(1,1,p.objects.size(),280.0,2,p); CHECK(!r.done); CHECK(!r.target);
    r=s.Step(1,1,p.objects.size(),280.0,2,p); CHECK(r.done); CHECK(r.target==4);
}
TEST(barge_scan_revalidates_replacements_and_preserves_tie_order) {
    MockDoorObjects p{{{11,0,true},{12,0,true},{13,200,true}}}; mevr::BargeTargetScan s;
    auto r=s.Step(1,1,p.objects.size(),0,3,p); CHECK(!r.done);
    p.objects[0].id=99; r=s.Step(1,1,p.objects.size(),0,3,p); CHECK(r.done); CHECK(r.target==12);
    p.objects[0].id=11; s.Reset(); s.Step(1,1,p.objects.size(),0,3,p);
    r=s.Step(1,1,p.objects.size(),0,3,p); CHECK(r.done); CHECK(r.target==11);
}
TEST(barge_scan_restarts_on_array_shrink_and_owner_change) {
    MockDoorObjects p{{{11,0,true},{12,100,true},{13,200,true}}}; mevr::BargeTargetScan s;
    CHECK(!s.Step(1,1,p.objects.size(),0,1,p).done);
    p.objects.resize(2); CHECK(!s.Step(1,1,p.objects.size(),100,1,p).done);
    CHECK(!s.Step(2,1,p.objects.size(),100,1,p).done);
    auto r=s.Step(2,1,p.objects.size(),100,1,p); CHECK(!r.done);
    r=s.Step(2,1,p.objects.size(),100,2,p); CHECK(r.done); CHECK(r.target==12);
}
TEST(barge_scan_growth_waits_for_next_pass_and_filters_invalid) {
    MockDoorObjects p{{{11,50,true},{12,100,false}}}; mevr::BargeTargetScan s;
    CHECK(!s.Step(1,1,p.objects.size(),0,1,p).done); p.objects.push_back({13,0,true});
    CHECK(!s.Step(1,1,p.objects.size(),0,1,p).done);
    auto r=s.Step(1,1,p.objects.size(),0,2,p); CHECK(r.done); CHECK(r.target==11);
    s.Reset(); s.Step(1,1,p.objects.size(),0,3,p); r=s.Step(1,1,p.objects.size(),0,3,p);
    CHECK(r.done); CHECK(r.target==13);
}
TEST(barge_scan_restarts_scoring_after_motion_and_world_change) {
    MockDoorObjects p{{{11,0,true},{12,100,true},{13,200,true}}}; mevr::BargeTargetScan s;
    s.Step(1,1,3,0,3,p); CHECK(!s.Step(1,1,3,0,1,p).done);
    CHECK(!s.Step(1,1,3,200,1,p).done);
    auto r=s.Step(1,1,3,200,3,p); CHECK(r.done); CHECK(r.target==13);
    s.Reset(); s.Step(1,1,3,0,2,p);
    CHECK(!s.Step(1,2,3,0,2,p).done);
    CHECK(!s.Step(1,2,3,0,1,p).done);
    r=s.Step(1,2,3,0,3,p); CHECK(r.done); CHECK(r.target==11);
}
TEST(barge_scan_progresses_during_sustained_movement_without_wrong_target) {
    MockDoorObjects p; for(unsigned i=0;i<20;++i)p.objects.push_back({100+i,double(i)*50,true});
    mevr::BargeTargetScan s; s.Step(1,1,p.objects.size(),0,20,p);
    bool done=false; unsigned target=0; double pos=0;
    for(int frame=0;frame<30 && !done;++frame) {pos+=30;auto r=s.Step(1,1,p.objects.size(),pos,2,p);done=r.done;target=r.target;}
    CHECK(done);
    if(done) {const unsigned expected=100+static_cast<unsigned>(std::floor((pos+24.999)/50.0));CHECK(target==expected);}
}
TEST(barge_scan_reads_stay_within_budget_per_step) {
    MockDoorObjects p; for(unsigned i=0;i<50;++i)p.objects.push_back({100+i,double(i)*50,true});
    mevr::BargeTargetScan s; s.Step(1,1,p.objects.size(),0,50,p);
    bool done=false; unsigned maxReads=0; double pos=0;
    for(int frame=0;frame<40 && !done;++frame) {pos+=30;p.reads=0;done=s.Step(1,1,p.objects.size(),pos,3,p).done;if(p.reads>maxReads)maxReads=p.reads;}
    CHECK(done);
    CHECK(maxReads<=3+4); // бюджет плюс ограниченная перепроверка победителя
}
TEST(barge_scan_rechecks_winner_that_moved_or_vanished) {
    MockDoorObjects p{{{11,0,true},{12,100,true},{13,300,true}}}; mevr::BargeTargetScan s;
    s.Step(1,1,3,0,3,p);
    p.objects[0].x=1000;                       // ближайший уехал до замера остальных
    auto r=s.Step(1,1,3,0,3,p); CHECK(r.done); CHECK(r.target==12);
    p.objects[0].x=0; s.Reset(); s.Step(1,1,3,0,3,p); CHECK(!s.Step(1,1,3,0,2,p).done);
    p.objects[0].eligible=false;               // победитель исчез между замером и публикацией
    r=s.Step(1,1,3,0,1,p); CHECK(r.done); CHECK(r.target==12);
    for(auto& o:p.objects)o.eligible=false; s.Reset(); s.Step(1,1,3,0,3,p);
    r=s.Step(1,1,3,0,3,p); CHECK(r.done); CHECK(r.target==0);
}
