#pragma once
#include "coop_selected_baseline.h"
namespace coop_world {
// Physics accepts rigid transforms, not arbitrary finite matrices.
inline bool initial_pose_rigid(const std::array<float,12>& p)
{
    for(float v:p) if(!std::isfinite(v)) return false;
    for(unsigned a=0;a<3;++a) for(unsigned b=a;b<3;++b) {
        float dot=0;for(unsigned c=0;c<3;++c) dot+=p[a*3+c]*p[b*3+c];
        if(!std::isfinite(dot) || std::fabs(dot-(a==b?1.f:0.f))>.002f) return false;
    }
    const float det=p[0]*(p[4]*p[8]-p[5]*p[7])-p[1]*(p[3]*p[8]-p[5]*p[6])+p[2]*(p[3]*p[7]-p[4]*p[6]);
    return std::isfinite(det) && std::fabs(det-1.f)<=.002f;
}
inline bool initial_pose_matches(const std::array<float,12>& a,const std::array<float,12>& b)
{
    if(!initial_pose_rigid(a)||!initial_pose_rigid(b))return false;
    for(unsigned i=0;i<12;++i) if(std::fabs(a[i]-b[i])>(i<9?.0002f:.002f))return false;
    return true;
}
// Ragdoll root reconstruction includes inverse animated-bone transforms. Small
// non-orthogonality is not an authoritative world scale. Export only the rigid
// pose, with bounded admission; never normalize a reflection or arbitrary scale.
inline bool canonical_ragdoll_pose(std::array<float,12>& pose)
{
    for(float v:pose)if(!std::isfinite(v))return false;
    for(unsigned a=0;a<3;++a)for(unsigned b=a;b<3;++b){
        float dot=0;for(unsigned c=0;c<3;++c)dot+=pose[a*3+c]*pose[b*3+c];
        // Snork bind poses include small per-axis scale (measured squared
        // length 1.0242) as well as shear. This check is for native shell
        // reconstruction; network root transforms still have to be rigid.
        if(a==b ? (dot<.95f*.95f || dot>1.05f*1.05f) : std::fabs(dot)>.035f)return false;
    }
    auto p=pose;
    const float det=p[0]*(p[4]*p[8]-p[5]*p[7])-p[1]*(p[3]*p[8]-p[5]*p[6])+p[2]*(p[3]*p[7]-p[4]*p[6]);
    if(det<.85f || det>1.16f)return false;
    const float len=std::sqrt(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]);
    for(unsigned c=0;c<3;++c)p[c]/=len;
    const float dot=p[0]*p[3]+p[1]*p[4]+p[2]*p[5];
    for(unsigned c=0;c<3;++c)p[3+c]-=dot*p[c];
    const float jlen=std::sqrt(p[3]*p[3]+p[4]*p[4]+p[5]*p[5]);
    for(unsigned c=0;c<3;++c)p[3+c]/=jlen;
    p[6]=p[1]*p[5]-p[2]*p[4];p[7]=p[2]*p[3]-p[0]*p[5];p[8]=p[0]*p[4]-p[1]*p[3];
    if(!initial_pose_rigid(p))return false;
    pose=p;return true;
}
}
