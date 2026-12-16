# Ночной отчёт 16 декабря 2026

Точка отката до ночи: `dcf55ab` (`pre-night snapshot`), запушен в `main`.
Протокол в дереве на старте: 100. Exe `27740672`, SHA256 `65E7AC8FFAD60554275B15F849AA7685B86FE16C03081991AB34A2F3D32CA8EF`.
План: шаг 3 почти готов, шаг 4 не начат. Дальше A–C и стоп.

## A. Повторный заход: труп на месте и обыскивается

Статус: в работе.

Допущение: идти пешком до перехода нельзя надёжно без человека. Команда `coop_dbg go <уровень>` двигает актёра на переход и вызывает тот же `coop_travel_touch`, что и контакт с переходом. `coop_dbg kill` убивает ближайшее живое существо обычным `KillEntity`. Канал `appdata\coop_cmd.txt` читается каждый кадр. Все эти строки помечены `[COOP-DBG]`.

Прогон 1, 07:05: хост дошёл до `Starting Main Loop`, файл `Game\appdata\coop_cmd.txt` лежал на диске (`coop_dbg where`, ASCII), в логе нет ни одной `[COOP-DBG]`. Exe тот, что собран (SHA256 `9A1CF143…`, `27748352`). Причина: `$app_data_root$` в `fsgame.ltx` без уведомлений, `FS.exist` смотрит кэш файлов со старта и не видит файл, созданный после запуска. В уровень не входили, потому что команда `start server` так и не выполнилась.

## B. Смерть игрока без экрана конца и без нового сейва

Статус: не начато.

В коде уже есть `coop_suppress_game_over` при `InMap` и `MSG_DIED` (`* coop local player died`, `* coop player died`). Команды `coop_reload` в дереве нет.

## C. coop_reload и сценарии а, б, в

Статус: не начато. Зависит от B.

## [COOP-DBG]

- `Engine/xray-monolith/src/xrGame/coop_session.cpp` — `coop_debug_poll`, команда `coop_dbg`
- `Engine/xray-monolith/src/xrGame/coop_session.h` — объявление `coop_debug_poll`
- `Engine/xray-monolith/src/xrGame/GamePersistent.cpp` — вызов `coop_debug_poll` в `OnFrame`
- `Engine/xray-monolith/src/xrGame/level_changer.cpp` / `.h` — `debug_fire`, `coop_debug_fire_level`

## Решения

- Незакоммиченные `graphify.mdc`, личная заметка и `launch_three_windows.ps1` ушли в `pre-night snapshot`, чтобы дерево было чистым.
- Проверка шага 3 идёт на Болота (`k00_marsh`), как в прошлых прогонах, не на Свалку из текста плана.
- Мясо, срезанное и брошенное на землю, в этот заход не переносится. Критерий A — труп в точке `at=` и его можно обыскать.
