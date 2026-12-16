#pragma once

// Этап 5 контракта Docs\slice-a.md: сессия, реплика и её срок жизни.
// Пока игрок не ввёл host или join, сокет не открывается и эти функции ничего не меняют.
// Реплика принадлежит сессии. Резервы освобождаются при закрытии сессии.

void coop_register_commands();
void coop_tick();
void coop_shutdown();
// [COOP-DBG] reads $app_data_root$\coop_cmd.txt and runs each line in the console.
void coop_debug_poll();

// true: вызывающий обязан выйти, не начав загрузку или смену карты.
// Срабатывает только из состояния InMap. Быстрое сохранение сюда не входит.
// До InMap загрузка разрешена, но отменяет слушатель/рукопожатие старого уровня.
// Read-only gate for native level-changer contacts and invitations.
bool coop_level_change_locked();
bool coop_reject_level_change();
// Names the authority of an empty destination. The named peer then loads that
// map from the host registry; the session stays up and the other player stays.
// x,y,z,yaw are the destination of the level changer the actor is touching.
void coop_travel_touch(const char* level_name, u16 graph_id, float x, float y, float z, float yaw);
// True while a named authority is unloading its old map. net_Stop must not close the socket.
bool coop_session_holds_level();
// The other player is on this map and inside radius of the point. Solo and an empty session return false.
bool coop_remote_player_near(float x, float y, float z, float radius);
// kind 1: mirror asks the map authority to hit a breakable. kind 2: that authority says it broke.
void coop_break_send(u8 kind, u32 life, float power, u8 hit_type);
bool coop_break_authority();
// The map authority tells the session host that an existing creature on its map died.
void coop_map_death_send(u16 id);
bool coop_reject_load();
// Only the active co-op session suppresses the local single-player death tutorial.
bool coop_suppress_game_over();
void coop_note_save(const char* name);
bool coop_character_submit(const char* name, const char* faction, const char* spawn, const char* icon, const char* gear);
void coop_character_cancel();
bool coop_harvest_request(u16 local,unsigned knife,unsigned condition,bool kit,const char* part);
