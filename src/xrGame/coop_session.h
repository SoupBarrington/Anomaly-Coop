#pragma once

// Этап 5 контракта Docs\slice-a.md: сессия, реплика и её срок жизни.
// Пока игрок не ввёл host или join, сокет не открывается и эти функции ничего не меняют.
// Реплика принадлежит сессии. Резервы освобождаются при закрытии сессии.

void coop_register_commands();
void coop_tick();
void coop_shutdown();

// true: вызывающий обязан выйти, не начав загрузку или смену карты.
// Срабатывает только из состояния InMap. Быстрое сохранение сюда не входит.
// До InMap загрузка разрешена, но отменяет слушатель/рукопожатие старого уровня.
// Read-only gate for native level-changer contacts and invitations.
bool coop_level_change_locked();
bool coop_reject_level_change();
bool coop_reject_load();
// Only the active co-op session suppresses the local single-player death tutorial.
bool coop_suppress_game_over();
bool coop_character_submit(const char* name, const char* faction, const char* spawn, const char* icon, const char* gear);
void coop_character_cancel();
bool coop_harvest_request(u16 local,unsigned knife,unsigned condition,bool kit,const char* part);
