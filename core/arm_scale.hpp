#pragma once
#include "arm_solve.hpp"
namespace mevr { namespace arm {
// Fresh animation/component-space pose only; do not feed the previous result back.
// This changes segment positions, never wrist/finger size or world mesh scale.
inline ArmOut SolveScaledArm(const ArmIn& fresh,float scale=1.f){
 if(scale==1.f)return Solve(fresh); // Preserve the exact legacy/off path.
 ArmOut failed{};failed.shoulder=fresh.shoulder;failed.elbow=fresh.elbow;
 failed.wrist=fresh.wrist;failed.wristOld=fresh.wrist.t;
 if(!std::isfinite(scale)||scale<1.f||scale>1.4f||fresh.slack!=1.f||
    !std::isfinite(fresh.pinMax)||fresh.pinMax<0||!Finite(fresh.target)||!Finite(fresh.pole))return failed;
 auto finiteBone=[](const Bone& b){return Finite(b.t)&&Finite(b.ax[0])&&Finite(b.ax[1])&&Finite(b.ax[2]);};
 auto rigidAxes=[](const Bone& bone){
  for(int k=0;k<3;++k){const float n=Len(bone.ax[k]);if(!std::isfinite(n)||std::fabs(n-1.f)>.001f)return false;}
  return std::fabs(Dot(bone.ax[0],bone.ax[1]))<=.001f&&
         std::fabs(Dot(bone.ax[0],bone.ax[2]))<=.001f&&std::fabs(Dot(bone.ax[1],bone.ax[2]))<=.001f;
 };
 if(!finiteBone(fresh.shoulder)||!finiteBone(fresh.elbow)||!finiteBone(fresh.wrist))return failed;
 if(!rigidAxes(fresh.shoulder)||!rigidAxes(fresh.elbow)||!rigidAxes(fresh.wrist))return failed;
 if(fresh.handFromController&&(!Finite(fresh.fingers)||!Finite(fresh.palm)||
    !Finite(fresh.fingersAxisSign)||!Finite(fresh.palmAxisSign)))return failed;
 const float sourceA=Len(fresh.elbow.t-fresh.shoulder.t),sourceB=Len(fresh.wrist.t-fresh.elbow.t);
 if(!std::isfinite(sourceA)||!std::isfinite(sourceB)||!(sourceA>1&&sourceB>1))return failed;
 const float expectedA=sourceA*scale,expectedB=sourceB*scale;
 auto lengthMatches=[](float actual,float expected){return std::isfinite(actual)&&std::isfinite(expected)&&std::fabs(actual-expected)<=std::max(.001f,expected*.0001f);};
 ArmIn prepared=fresh;
 prepared.elbow.t=fresh.shoulder.t+(fresh.elbow.t-fresh.shoulder.t)*scale;
 prepared.wrist.t=prepared.elbow.t+(fresh.wrist.t-fresh.elbow.t)*scale;
 const float a=Len(prepared.elbow.t-prepared.shoulder.t),b=Len(prepared.wrist.t-prepared.elbow.t);
 if(!Finite(prepared.elbow.t)||!Finite(prepared.wrist.t)||!std::isfinite(a)||!std::isfinite(b)||
    !(a>1&&b>1)||!std::isfinite(a+b))return failed;
 if(!lengthMatches(a,expectedA)||!lengthMatches(b,expectedB))return failed;
 // Finite coordinates can still overflow the legacy float squared norm.
 if(!std::isfinite(Len(prepared.target-prepared.shoulder.t)))return failed;
 ArmOut result=Solve(prepared);
 if(!result.ok||!finiteBone(result.shoulder)||!finiteBone(result.elbow)||!finiteBone(result.wrist))return failed;
 if(!rigidAxes(result.shoulder)||!rigidAxes(result.elbow)||!rigidAxes(result.wrist))return failed;
 for(float v:result.handDelta.m)if(!std::isfinite(v))return failed;
 const float solvedA=Len(result.elbow.t-result.shoulder.t),solvedB=Len(result.wrist.t-result.elbow.t);
 if(!lengthMatches(solvedA,expectedA)||!lengthMatches(solvedB,expectedB))return failed;
 // Children are still in the original animation pose. Preserve their original pivot.
 result.wristOld=fresh.wrist.t;
 return result;
}
}}
