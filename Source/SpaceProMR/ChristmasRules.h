#pragma once
#include <array>
#include <cstdint>
#include <cmath>
namespace ChristmasRules {
// Centimetres, hand tracking only. Re-arm requires separation; lost tracking cannot clap.
struct ClapGesture {
 bool armed=false,previous=false; float last=0,age=0,cooldown=0;
 bool Step(bool valid,bool handsFree,float separation,float dt) {
  cooldown=std::fmax(0.f,cooldown-std::fmax(0.f,dt));
  if(!valid || !handsFree || dt<=0 || dt>.15f) { armed=previous=false; age=0; return false; }
  if(!previous) { last=separation; previous=true; return false; }
  float speed=(last-separation)/dt; last=separation;
  if(std::fabs(speed)>500.f) { armed=false; age=0; return false; }
  if(separation>28.f && cooldown<=0) { armed=true; age=0; }
  if(armed) age+=dt;
  if(age>1.2f) armed=false;
  if(armed && separation<13.f && speed>45.f) { armed=false; cooldown=2.f; return true; }
  return false;
 }
};
inline bool CanGrabOrnament(int hand) { return hand==1 || hand==2; }
struct TreeTurnGesture {
 bool active=false,wasDown=false; float last=0;
 float Step(bool tracked,bool down,bool onTree,float lateral,float dt) {
  if(!tracked || dt<=0 || dt>.2f) { active=false; wasDown=true; return 0; }
  if(!down) { active=false; wasDown=false; return 0; }
  if(!wasDown) { active=onTree; last=lateral; wasDown=true; return 0; }
  if(!active) return 0;
  float delta=lateral-last; last=lateral;
  if(std::fabs(delta)>std::fmax(4.f,dt*150.f)) { active=false; return 0; }
  return std::fmax(-6.f,std::fmin(6.f,-delta*1.8f));
 }
};
inline bool CanCommitDrop(bool tracked,bool down) { return tracked && !down; }
inline bool RayTarget(float depth,float distanceSquared,float radius) { return depth>0 && depth<=500 && distanceSquared<=radius*radius; }
struct WaveGesture {
 struct Sample { float x,t; };
 std::array<Sample,96> history{};
 int head=0,count=0;
 float clock=0,cooldown=0;
 bool Step(bool tracked,bool open,float lateral,float dt) {
  cooldown=std::fmax(0.f,cooldown-dt);
  if(!tracked || !open || dt<=0 || dt>.2f || cooldown>0 || !std::isfinite(lateral)) {
   count=0; clock=0; return false;
  }
  clock+=dt;
  constexpr int N=96;
  // Hand tracking can update less often than the display. Reject teleports, not repeated samples.
  if(count && std::fabs(lateral-history[(head+N-1)%N].x)>std::fmax(12.f,dt*360.f)) count=0;
  for(int i=1;i<=count;++i) {
   const auto& s=history[(head+N-i)%N];
   const float age=clock-s.t;
   if(age>.65f) break;
   if(age>=.08f && std::fabs(lateral-s.x)>=18.f) {
    count=0; cooldown=2; return true;
   }
  }
  history[head]={lateral,clock}; head=(head+1)%N;
  if(count<N) ++count;
  return false;
 }
};
inline bool Pinch(bool previous,bool tracked,float distanceCm) { return tracked && distanceCm < (previous ? 3.8f : 2.3f); }
inline bool CanAttach(int occupant,int item) { return occupant < 0 || occupant == item; }
inline std::array<int,3> DrawGifts(uint32_t seed) {
 std::array<int,5> bag{0,1,2,3,4};
 for(int i=4;i>0;--i) { seed=1664525u*seed+1013904223u; int j=seed % (i+1); int t=bag[i]; bag[i]=bag[j]; bag[j]=t; }
 return {bag[0],bag[1],bag[2]};
}
}

