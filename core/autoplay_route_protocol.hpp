#pragma once
#include "shm_protocol.hpp"

namespace mevr {
// Additive route-only observation channel. Mapping name is Local\\mevr_route_obs_v1;
// it deliberately does not alter or extend any v5 payload/ABI.
struct AutoplayRouteObservation {
    uint64_t obs_seq=0, game_tick=0;
    uint32_t pawn=0;
    float x=0, feet=0, z=0, vx=0, vy=0, vz=0;
    float centerZ=0, halfH=0, headingX=0, headingZ=-1;
    uint8_t phys=0, move=0, valid=0, gameplay=0, puppet=0, headingValid=0, reserved[2]={};
};
using AutoplayRouteBlock=SeqBlock<AutoplayRouteObservation>;
constexpr const char* kAutoplayRouteMapping="Local\\mevr_route_obs_v1";
}
