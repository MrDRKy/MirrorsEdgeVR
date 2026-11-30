#include "harness.hpp"
#include "../core/controller_arm.hpp"
using namespace mevr::arm;
namespace {
ArmIn WorldInput(int hand,bool singular,bool far){
    const float sign=hand?-1.f:1.f;ArmIn in;
    auto bone=[](V3 p){return Bone{{{1,0,0},{0,1,0},{0,0,1}},p};};
    in.shoulder=bone({});in.elbow=bone({25*sign,0,0});in.wrist=bone({51*sign,0,0});
    in.target=far?V3{65*sign,0,10}:V3{30*sign,0,10};in.pinMax=15;
    in.pole=singular?Norm(in.target):V3{sign*.5f,-1,.35f};
    in.handFromController=true;in.fingers={sign,0,0};in.palm={0,0,1};in.fingersAxisSign={sign,0,0};in.palmAxisSign={0,sign,0};return in;
}
}
TEST(world_axes_solver_keeps_world_geometry_history_and_pin_for_representations){
    for(int hand=0;hand<2;++hand)for(bool singular:{false,true})for(bool far:{false,true}){
        const auto world=WorldInput(hand,singular,far);ControllerArmHistory reference,moving;
        for(int n=0;n<50;++n){
            const float angle=n*.17f,c=std::cos(angle),s=std::sin(angle);const V3 basis[3]={{c,s,0},{-s,c,0},{0,0,1}};
            auto inv=[&](V3 p){return V3{Dot(p,basis[0]),Dot(p,basis[1]),Dot(p,basis[2])};};
            auto fwd=[&](V3 p){return basis[0]*p.x+basis[1]*p.y+basis[2]*p.z;};
            auto in=world;for(auto* b:{&in.shoulder,&in.elbow,&in.wrist}){b->t=inv(b->t);for(auto& ax:b->ax)ax=inv(ax);}
            in.target=inv(in.target);in.pole=inv(in.pole);in.fingers=inv(in.fingers);in.palm=inv(in.palm);
            const auto a=SolveControllerArm(world,hand,1.15f,1000+n*14,reference);
            const auto b=SolveControllerArmWorldAxes(in,hand,1.15f,1000+n*14,moving,basis);
            CHECK(a.ok&&b.ok);CHECK_NEAR(Len(a.shoulder.t-fwd(b.shoulder.t)),0,.001);CHECK_NEAR(Len(a.elbow.t-fwd(b.elbow.t)),0,.001);CHECK_NEAR(Len(a.wrist.t-fwd(b.wrist.t)),0,.001);
            CHECK_NEAR(Len(reference.pole-moving.pole),0,.0001);
        }
    }
}
TEST(world_axes_solver_invalid_basis_leaves_history_intact){
    auto in=WorldInput(0,false,false);ControllerArmHistory history;
    const V3 good[3]={{1,0,0},{0,1,0},{0,0,1}};CHECK(SolveControllerArmWorldAxes(in,0,1.15f,1000,history,good).ok);const auto before=history;
    const V3 bad[3]={{1,0,0},{1,0,0},{0,0,1}};CHECK(!SolveControllerArmWorldAxes(in,0,1.15f,1014,history,bad).ok);
    CHECK(history.stamp==before.stamp);CHECK_NEAR(Len(history.pole-before.pole),0,1e-7);CHECK_NEAR(history.chainTwist,before.chainTwist,1e-7);
    const V3 anisotropic[3]={{2,0,0},{0,1,0},{0,0,1}};CHECK(!SolveControllerArmWorldAxes(in,0,1.15f,1014,history,anisotropic).ok);CHECK(history.stamp==before.stamp);
}
