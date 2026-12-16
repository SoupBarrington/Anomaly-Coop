#pragma once
#include "coop_replica_protocol.h"

class xrServer;

bool coop_capture_appearance(coop_wire::Appearance& appearance);
bool coop_capture_pose(coop_wire::Pose& pose);
uint32_t coop_presentation_time_ms();
bool coop_local_alive();
bool coop_validate_appearance(const coop_wire::Appearance& appearance);
bool coop_create_replica(xrServer* server, u32 epoch, u16 id, const coop_wire::Appearance& appearance);
bool coop_update_replica_appearance(const coop_wire::Appearance& appearance);
void coop_destroy_replica();
void coop_apply_pose(const coop_wire::Pose& pose);
void coop_update_replica();
void coop_freeze_replica();
void coop_play_muzzle(uint8_t mode, float x, float y, float z);
bool coop_replica_fire_point(uint8_t mode, float& x, float& y, float& z);
void coop_observer_tracer(uint8_t mode, float x, float y, float z);
bool coop_has_replica();
const char* coop_replica_name();
