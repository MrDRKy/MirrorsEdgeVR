#pragma once
#include <cstddef>
#include <cstring>
#include <cstdint>
namespace mevr::arm {
// Actual RefSkeleton: CH_TKY_Crim_Fixer_1P.upk SHA256 1190BEB0...B972.
struct MeRigBone {const char* name;int parent;};
inline constexpr MeRigBone kMeRig74[]={
{"root",0},{"Hips",0},{"Spine",1},{"Spine1",2},{"LeftUpLeg",1},{"LeftLeg",4},{"LeftFoot",5},{"LeftToeBase",6},{"LeftUpLegRoll",4},
{"RightUpLeg",1},{"RightLeg",9},{"RightFoot",10},{"RightToeBase",11},{"RightUpLegRoll",9},{"SpineX",0},{"SpineXLeft",14},{"LeftShoulder",15},
{"LeftArm",16},{"LeftForeArm",17},{"LeftHand",18},{"LeftWeapon",19},{"LeftHandMiddle0",19},{"LeftHandMiddle1",21},{"LeftHandMiddle2",22},{"LeftHandMiddle3",23},
{"LeftHandRing0",19},{"LeftHandRing1",25},{"LeftHandRing2",26},{"LeftHandRing3",27},{"LeftHandPinky0",19},{"LeftHandPinky1",29},{"LeftHandPinky2",30},{"LeftHandPinky3",31},
{"LeftHandIndex0",19},{"LeftHandIndex1",33},{"LeftHandIndex2",34},{"LeftHandIndex3",35},{"LeftHandThumb1",19},{"LeftHandThumb2",37},{"LeftHandThumb3",38},{"LeftWristRoll",19},{"LeftForeArmRoll",18},
{"Neck",14},{"Head",42},{"SpineXRight",14},{"RightShoulder",44},{"RightArm",45},{"RightForeArm",46},{"RightHand",47},{"RightWeapon",48},
{"RightHandMiddle0",48},{"RightHandMiddle1",50},{"RightHandMiddle2",51},{"RightHandMiddle3",52},{"RightHandRing0",48},{"RightHandRing1",54},{"RightHandRing2",55},{"RightHandRing3",56},
{"RightHandPinky0",48},{"RightHandPinky1",58},{"RightHandPinky2",59},{"RightHandPinky3",60},{"RightHandIndex0",48},{"RightHandIndex1",62},{"RightHandIndex2",63},{"RightHandIndex3",64},
{"RightHandThumb1",48},{"RightHandThumb2",66},{"RightHandThumb3",67},{"RightWristRoll",48},{"LeftHand_GameIK",48},{"RightForeArmRoll",47},{"EyeJoint",0},{"CameraJoint",72}};
static_assert(sizeof(kMeRig74)/sizeof(kMeRig74[0])==74);
inline bool MatchMeRigBone(size_t count,size_t index,const char* name,int parent) {
    return count==74&&index<74&&name&&parent==kMeRig74[index].parent&&std::strcmp(name,kMeRig74[index].name)==0;
}
struct MeRigLayout {bool valid=false;uint32_t stride=0,parentOffset=0;};
template<class ReadWord,class NameOf>
MeRigLayout DiscoverMeRig74(uint32_t data,uint32_t count,ReadWord readWord,NameOf nameOf) {
    if(data<0x10000||count!=74)return {};
    uint32_t reads=0,matches=0;MeRigLayout result;
    auto read=[&](uint64_t address,uint32_t* value){return address<=UINT32_MAX&&++reads<=20000&&readWord((uint32_t)address,value);};
    // A layout is accepted only after all74 independent names and parent links agree.
    // No candidate address is written; ambiguity, truncation and budget exhaustion refuse the rig.
    for(uint32_t stride=24;stride<=192;stride+=4) {
        bool names=true;
        for(uint32_t id=0;id<74&&names;++id){uint32_t index=0,number=0;const uint64_t address=uint64_t(data)+stride*id;
            names=read(address,&index)&&read(address+4,&number)&&number==0;
            if(names)names=std::strcmp(nameOf(index),kMeRig74[id].name)==0;
        }
        if(!names)continue;
        uint32_t parents=0,parentOffset=0;
        for(uint32_t offset=8;offset+4<=stride;offset+=4){bool valid=true;
            for(uint32_t id=0;id<74&&valid;++id){uint32_t parent=0;valid=read(uint64_t(data)+stride*id+offset,&parent)&&parent==(uint32_t)kMeRig74[id].parent;}
            if(valid){++parents;parentOffset=offset;}
        }
        if(parents==1){++matches;result={true,stride,parentOffset};}
    }
    return matches==1&&reads<=20000?result:MeRigLayout{};
}
}
