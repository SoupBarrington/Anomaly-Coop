20 ноября: [составной перенос — очередь подключена к runtime](b12-parent-runtime-queue-report.md). Receipt перед Level OnEvent и полный захват после callbacks сохраняют reject→take, даже если server parent уже изменён второй раз. Сборка и probe.transfer() установлены в три копии; protocol=16 прежний. B1.2 6108 checks + 2 сценария, B0 103 группы, B1.1 PASS. Игровая приёмка между двумя NPC ожидается; same-life scalar callbacks во время pending, Common↔Personal и новые/удалённые lives остаются ограничениями.

20 ноября: [очередь завершения составного переноса](b12-parent-queue-report.md) готова отдельным компонентом. Сохраняет каждый server commit, промежуточную позу и порядок runtime-завершений; bounded pending/timeout, stale tickets и append failure проверены. 110 новых checks, полный B1.2 — 6058 PASS + 2 сценария. Exe/protocol=16 прежние. Далее подключение очереди к завершению игровых ownership handlers; составной перенос в игре пока не включён.

20 ноября, 04:10: [полный Parent для общей medkit](b12-parent-delivery-report.md) принят в сценарии отдельных drop/take, protocol=16. Видимость на открытой земле подтверждена пользователем; два Parent и все 8 live-окон совпали capture/apply/ACK до head11, ошибок нет. B1.2 остаётся открытым: составные host-переносы, новые/удалённые lives и дальнейшее расширение синхронизации.

20 ноября: [полный Parent event и применение общей medkit](b12-parent-delivery-report.md), protocol=16. 94-байтное событие с previous/новым owner, состоянием, позой/nav; ordered CJR2 replay, узкий inventory/physics writer и readback до ACK. B1.2 5947 checks + 2 сценария, B0 103 группы, B1.1 PASS. Сборка установлена в три копии; игровая приёмка ожидается. Common↔Personal и несколько незавершённых host-parent commits одной жизни остаются ограничениями; optional probe для отдельных drop/take установлен.

20 ноября: [план смены владельца общей medkit](b12-parent-plan-report.md) готов отдельно от runtime. Проверяет текущий common catalog/жизни/owner capability/циклы; выброс требует авторитетную позу, личные домены явно отклоняются. 49 новых checks, B1.2 всего 5484 PASS + 2 сценария. Exe/protocol=15 прежние. Далее полный parent-переход с позой и ordered replay/runtime, без молчаливого ACK RegistryParent.

20 ноября, 03:29: [mirror death, protocol=15](b12-mirror-death-report.md) принят. В логе один переход смерти в after561/head566 и ещё 20 успешных диапазонов после него; всего 278 capture/apply/ACK совпали до head593, ошибок нет. Полный сценарий подтверждён пользователем; rejoin к трупу/solo save-load в доступных логах отдельно не представлены. Далее parent/новые lives/создание-удаление, сглаживание остаётся отдельно.

20 ноября, 03:21: [смерть dog_weak и локальный corpse shell, protocol=15](b12-mirror-death-report.md) подключены и установлены в три копии. Narrow mirror writer без штатных Die/Lua/отношений, preflight всех целей, physical readback до ACK. B1.2 5435 checks + 2 сценария, B0 102 группы, B1.1 PASS; сборка exit=0. Игровая приёмка ragdoll ожидается; полный loot/костная поза/создание новых lives ещё не поддержаны.

20 ноября: [план перехода dog_weak в смерть](b12-death-plan-report.md) готов в отдельном opt-in режиме. Одно действие на life, порядок sequence, at_death отдельно от финальной позы; конфликт временных отметок/незавершённая смерть отвергаются. 106 новых checks, B1.2 всего 5390 PASS + 2 сценария. Runtime остаётся StableOnly, exe/protocol=14 прежние. Далее узкий mirror death writer/физика без повторных world callbacks, затем сборка и игровая приёмка.

20 ноября, 03:11: [CJR2 в InMap, protocol=14](b12-cjr2-session-report.md) принят. Snapshot1/base129: 775 диапазонов до head1347; snapshot2/base1378: 37 до head1500. Capture/apply/ACK совпали, цепочки непрерывны, 810 live-диапазонов, ошибок нет. Пользователь видит повторение движения, но оно дёрганное: интерполяция ещё не реализована. Далее lifecycle/parent/классификация и представление; B1.2 остаётся открытым.

20 ноября, 03:04: [CJR2 подключён к bootstrap и InMap, protocol=14](b12-cjr2-session-report.md), установлен в три копии. Курсор сохраняется после входа, следующие диапазоны идут от applied ACK; bounded transfer/30-секундный timeout, накопленное состояние/readback. B0 101 группа PASS, B1.2 5284 checks + 2 сценария, B1.1 PASS, сборка exit=0. Игровая приёмка ожидается. Поддержаны State существующих dog_weak/medkit; lifecycle/parent/unknown life явно отклоняются, анимации/B2 не включены.

20 ноября: [приём CJR2 и накопленное применение](b12-window-replay-report.md) готовы отдельно от session. Каждый диапазон продолжает подтверждённые строки прошлого head; повтор/пропуск отвергаются до writer, ошибка readback не двигает applied. Новый стенд 898 checks + 12 native bridge, B1.2 всего 5249 PASS + 2 сценария. Exe/protocol=13 прежние; далее подключение CJR2 к session/runtime и игровой прогон после новой сборки.

20 ноября: [CJR2 и курсор последовательных диапазонов](b12-journal-window-report.md) готовы отдельно от runtime. Исходный checkpoint сохраняется, after/head отделены от base; новый диапазон разрешён после точного sent→applied ACK. 429 новых проверок, B1.2 всего 4339 PASS + 2 сценария. Exe/protocol=13 прежние, игровая проверка не нужна. Далее приём/накопленное состояние planner и подключение к session; непрерывная передача пока не включена.

20 ноября, 02:44: [первый хвост и applied ACK, protocol=13](b12-tail-apply-report.md) приняты. Два входа: snapshot1/base128/head266/138 записей и snapshot2/base792/head865/73 записи совпали у host capture, client applied и host ACK; changed=1, verified=1. При release осталась ещё одна запись после каждого head (267/866): непрерывная догонка — следующий подшаг. Ошибок применения/входа нет; одиночный save/load подтверждён пользователем. B1.2.2 открыт.

20 ноября: [применение первого хвоста, protocol=13](b12-tail-apply-report.md) подключено к runtime. Сначала полный preflight selected/scalars/physics, затем запись/readback и отдельный applied ACK; хост двигает sent/applied курсор. Native B1.2 3910 checks PASS + 2 сценария, B0 98 групп PASS, B1.1 PASS; полная сборка exit=0. Установлено в три копии в 02:19, игровая приёмка ожидается. Передаётся один фиксированный диапазон; дальнейший suffix/lifecycle и непрерывная синхронизация ещё не готовы, B1.2.2 открыт.

# Модули правки

Текущая сборка: этап 5, протокол 4; смерть замораживает реплику и сохраняет сессию выжившего. [Отчёт и хеш](stage5-report.md), [контракт](stage5-protocol.md). Игровая приёмка подтверждена пользователем 13 ноября; тот же прогон закрыл A6 ([итог](slice-a-acceptance.md)). Записи A4 ниже исторические.

Актуальная сборка 13 ноября: этап 4, протокол 3, отдельная видимая реплика; игровая приёмка ожидается. [Результаты и хеш](stage4-report.md), [провод и жизненный цикл](stage4-protocol.md). Описания этапов 2/3 ниже сохранены как история.

Короткая карта только нашего кода. Остальная Anomaly здесь не описана.

С 13 ноября 2026 в движке реализован этап 3 контракта [slice-a.md](slice-a.md): сессия и резерв id, без тела. Реплики, чужого актора и порта карты `5448` в этом дереве нет. Приёмка — [stage3-report.md](stage3-report.md).

`coop_id_pool.h` оборачивает штатный генератор и хранит резервы; `xrServer.h` направляет в него обычные выдачу/освобождение. `id_generator.h` предоставляет снимок занятости и проверку доступности. `alife_switch_manager.cpp` ограждает временное освобождение/возврат id при переключении online/offline отдельной блокировкой; `Snapshot`/`Reserve` используют ту же блокировку, обычная выдача — только короткую блокировку генератора. `Level_network.cpp::net_Stop` закрывает сессию до уничтожения сервера.

| Что искать | Где |
|---|---|
| Кадр, типы сообщений, причины `Refuse` | `Engine\xray-monolith\src\xrGame\coop_session.cpp` |
| `host`, `join`, `leave`, `status` | `coop_register_commands` в том же файле, вызов из `console_commands.cpp` |
| Насос сокета каждый кадр | `coop_tick` из `GamePersistent::OnFrame` |
| Закрытие сессии при выходе процесса | `coop_shutdown` из деструктора `CGamePersistent` |
| Отказ смены карты из `InMap` | `game_sv_Single::change_level`, `CALifeUpdateManager::jump_to_level` |
| Отказ загрузки из `InMap` | `CCC_ALifeLoadFrom`, `CALifeUpdateManager::load_game` |
| Быстрое сохранение | не перехватывается |

Пока состояние `Idle`, `coop_tick` сразу выходит и сокет не открыт. `map_owner` пишется как `player_id` хоста. Клиент этим полем не становится.

Транспорт от 13 ноября: `finish_connect` проверяет writefds/exceptfds и SO_ERROR; `coop_tick` ограничивает рукопожатие 10 секундами; `parse_frames` разбирает поток между чтениями в `pump_peer`. `begin_close`/`pump_close`/`drain_close` дописывают последний кадр и завершают TCP за срок до 1 секунды. `g_refused`/`pump_refused` обслуживают отдельную ограниченную очередь отказов третьим клиентам. До InMap `coop_reject_load`/`coop_reject_level_change` разрешают действие, но закрывают старую сессию. Проверки и известные границы — [stage2-report.md](stage2-report.md).

Ниже — карта снятого мода. Этих символов в текущем движке нет, они лежат в `Abandoned`.

## Снятый мод

Короткая карта того кода. Если нужно «где сокет», «где очередь на карту», «где чужой игрок» снятой версии — смотреть сюда, не в текущий `xrGame`.

Сессия рассчитана на несколько игроков сразу. Проверка — три окна. Десять машин — тот же путь, не новая схема.

## Куда смотреть в первую очередь

Всё живое сидит в `Engine\xray-monolith\src\xrGame\coop_session.cpp`.

| Что искать | Где в этом файле |
|---|---|
| Порт сессии `5447`, порт карты `5448` | константы `COOP_PORT`, `COOP_PORT_MAP`. Хост сессии слушает `5447`. Авторитет карты, который **не** сессионный хост, слушает `5448` (`ensure_map_listen`). Срез по-прежнему может ехать через хост по `5447` |
| Несколько игроков | структура `coop_conn`, таблица `g_conn` (до 9), индекс `g_io`. `queue_bytes` пишет в соединение `g_io`. `queue_same_map` шлёт тем, кто на той же карте |
| Приём и разбор пакетов | `pump_sockets`, `pump_one`, `pump_in`. Слушающий сокет держит очередь 8 |
| Кто считает пустую карту | `map_gate`, `claim_gate`, `hand_map`. Первый запрос владеет картой. `MSG_LEFT` не стирает уже записанную новую карту игрока. `MSG_READY` несёт имя карты. Чужой срез не подменяет переход. Повтор того же файла игрока хост отклоняет |
| Живой срез карты | `send_slice`, `finish_travel`, `start_pull`, `deliver_pull`. Если авторитет не хост сессии, хост один раз забирает срез и отдаёт ждущим |
| Чужой игрок | `CRemoteActor` (`coop_remote_actor.cpp`), `CSE_ALifeCreatureRemoteActor`, секция `coop_remote_actor`. `send_actor` / `apply_actor_packet` / `send_child` / `apply_child_packet`. Поза — `queue_pose` / `apply_pose_packet` (`MSG_PUPPET`, в конце имя визуала). Повторный `MSG_ACTOR` на уже стоящей оболочке меняет только имя (`ChangeName`). Оружие оболочки не вешается на локальный HUD. Id оболочки — `g_self_id` + `hold_id`. После shared load — `service_remint`. Повторная рассылка — `coop_reannounce`. Удар зеркала по НПС — `MSG_NPC_HIT` (46). Уход — `MSG_GONE` → `destroy_remote_actor` |
| Предметы на карте | `MSG_ITEM` / `MSG_PICK`, `queue_items`, `apply_item_packet`. `MSG_DROP` снят: бросок — `ITEM_GROUND`. Подбор решает авторитет (`coop_request_pickup` / `coop_try_claim_item`). Зеркало само предмет не берёт. Карманы игрока — дети оболочки (`MSG_CHILD`), не `MSG_INV` |
| Места игроков | `savedgames\coop.places` рядом с сейвом. Функции `save_places`, `load_places`, `bind_world_places`. Роли хоста в файле нет |
| Файл игрока | `appdata\coop_player.txt`, 32 hex. Функция `player_file_id` |
| Номера объектов | `reclaim_registry_ids`, `coop_issue_id`. После смены карты хост снова занимает id реестра |
| Смерть игрока без перезагрузки | `player_died`. Общая загрузка только из `coop_reload` |
| Смена карты | `defer_level_change`. Хост тоже стоит в очереди и не грузит пустую карту раньше чужого первого запроса |

Номера сообщений в том же файле, перечисление рядом с `MSG_HELLO`:

| Номер | Имя | Зачем |
|---|---|---|
| 1–6 | HELLO, WELCOME, REJECT, PUPPET, ID_REQ, ID_ACK | вход, поза remote actor, выдача id |
| 7–11 | TRAVEL, GRANT, SLICE, SLICE_END, LEFT | переход и живой срез |
| 12–16 | DEATH, SPAWN, SAVE, NPC, PLAYER_DEAD | смерть, спавн, сейв, положения NPC |
| 17–20 | WORLD, WORLD_END, MENU, NEED_SLICE | файл сейва и запрос среза |
| 21–24 | COME, SEE_DEATH, PLACE, PLAYERS | приход, труп на этой карте, место, список мест |
| 25–28 | READY, WAIT, LEAD, GONE | авторитет догрузил карту, остальные ждут, карту забирает тот, кто дольше на ней, оболочка ушедшего игрока уничтожается |
| 29–31 | ITEM, PICK, DROP(снят) | положение предмета, просьба подобрать; 31 больше не шлётся |
| 32 | NEED_WORLD | новый игрок закончил создание персонажа и просит сейв мира |
| 33 | SURGE | выброс: хост раздаёт старт/стоп |
| 34–35 | PLAYER_HIT, SHOT | урон между игроками и дульный FX |
| 36 | WEATHER | погода карты от авторитета (имя + weight) |
| 37 | PDA | совет/новость ПДА на всю сессию через хоста |
| 38–39 | DISK, DISK_END | сейв на диск пирам без reload (chunks + notify/имя) |
| 40 | INV (снят) | был снимок секций карманов; заменён детьми `MSG_CHILD` |
| 41 | TIME | игровые часы хоста (`ALife::_TIME_ID` + time_factor) всем клиентам |
| 42 | TEST | только `-coop_autotest`: go-B / watch-loot / inv-token / done |
| 43–45 | ACTOR, CHILD, ACTOR_REQ | оболочка чужого игрока (`M_SPAWN coop_remote_actor`), её предметы-дети, запрос оболочки |

Смерть NPC на авторитете: инвентарь сбрасывается на землю и уходит `MSG_SPAWN`/`MSG_ITEM`. Смерть игрока: `alive=0` в позе → локальный `CRemoteActor::Die`, ragdoll обыскивается, лут в теле. Draw-only кукла и AI-прокси удалены.

`MSG_NPC` уходит раз в 40–70 мс и везёт до 40 живых существ: id, точку и угол модели, до трёх номеров уже играющих клипов и активный слот оружия. Берутся первые 40 онлайн-существ реестра, дальше список обрывается. Зеркало тянет точку за 100 мс и заводит тот же клип через `PlayCycle`, если номер сменился. Мёртвого НПС пакет больше не двигает: `Die` оставляет локальный ragdoll, как у чужого игрока. Кости, пули, частицы и звук не едут. Карманы, торговля и квесты этим пакетом не синхронизируются.

Выход из уровня не в момент перехода закрывает сессию. Клиент при этом отсоединяется, его оболочка пропадает у остальных (`MSG_GONE` → `GE_DESTROY`). Хост перед закрытием шлёт `MSG_MENU`: клиенты выходят в главное меню. Если соединение с хостом рвётся само, клиент тоже уходит в меню.

## Остальные файлы

| Файл | Что в нём искать |
|---|---|
| `Engine\xray-monolith\src\xrGame\coop_session.h` | Роли и вызовы `coop_host`, `coop_join`, `coop_status`, `coop_reload`, `coop_issue_id`, `coop_remote_actor_hit`, `coop_note_destroy` |
| `Engine\xray-monolith\src\xrGame\coop_remote_actor.h/.cpp` | Оболочка чужого игрока: поза, hit-forward, ragdoll |
| `Game\gamedata\configs\mod_system_coop_remote_actor.ltx` | секция `coop_remote_actor`, `class = O_RACTOR` |
| `Game\gamedata\scripts\coop_remote_actor.script` | пустой `init` (не `bind_actor`) |
| `Engine\xray-monolith\src\xrGame\coop_role.h` | `coop_is_mirror()` без консоли и winsock |
| `Engine\xray-monolith\src\xrGame\console_commands.cpp` | Команды `coop_host`, `coop_join`, `coop_status`, `coop_reload` |
| `Engine\xray-monolith\src\xrGame\xrServer.h` | `PerformIDgen`: зеркало не получает новый id само. Если хост выдал уже занятый id, клиент пропускает его и просит следующий |
| `Engine\xray-monolith\src\xrGame\id_generator.h` | `vfIsFree`: проверка, свободен ли номер, без фатала |
| `Engine\xray-monolith\src\xrGame\alife_update_manager.cpp` | На зеркале `shedule_Update` выходит сразу |
| `Engine\xray-monolith\src\xrGame\GameObject.cpp` | На зеркале скрипты обновляются только у своего актёра |
| `Engine\xray-monolith\src\xrGame\alife_simulator_base.cpp` | `spawn_item` и `create` на зеркале возвращают пусто. Объект с id 65535 не регистрируется |
| `Engine\xray-monolith\src\xrGame\alife_simulator_script.cpp` | `create` на онлайн-родителе и `create_ammo` тоже возвращают пусто |
| `Engine\xray-monolith\src\xrGame\GamePersistent.cpp` | Каждый кадр зовёт `coop_tick` |
| `Engine\xray-monolith\src\xrGame\alife_dynamic_object.cpp` | `on_register` не зовёт Lua, если id равен 65535 |
| `Engine\xray-monolith\src\xrGame\xrServer_sls_clear.cpp` | Пропавший ребёнок при выгрузке пропускается, процесс не падает |
| `Engine\xray-monolith\src\xrEngine\xr_object_list.cpp` | В конце `Unload` очередь уничтожения очищается |
| `Engine\xray-monolith\src\xrEngine\x_ray.cpp` | Проверка второго экземпляра осталась в исходнике и не компилируется |
| `Game\gamedata\scripts\axr_main.script` | Меню запоминается при открытии. `coop_open_new_game` открывает создание персонажа |

Вход из главного меню сидит в `boot_from_menu` / `flush_pending` внутри `coop_session.cpp`. `coop_join` из меню держит сокет (`g_menu_join`): отсутствие уровня больше не считается выходом из игры. Хост на `HELLO` смотрит `coop.places`: игрок есть — `WELCOME` и сразу сейв мира; игрока нет — `WELCOME` с флагом создания персонажа, без сейва. Клиент открывает `axr_main.coop_open_join_character`, после выхода на настоящую карту шлёт `NEED_WORLD`, хост записывает место и отдаёт сейв.

Та же копия `axr_main.script` лежит в `Engine\xray-monolith\gamedata\scripts`. Игра читает файл из `Game\gamedata`.

## Тесты

- In-engine: `-coop_autotest` / `coop_autotest_enable` → `run_autotest()` пишет `* coop_test: PASS|FAIL …` и `* coop_test: DONE`.
- Трёхпроцессный раннер: `Docs\coop-autotest.ps1` (Game / Game copy / Game copy 2).
- Матрица синка A–K: `Docs\sync-matrix.md`. Отчёт прогона: `Docs\test-report.md`.

## Чего в коде ещё нет / узко

- Прямой pull среза по `5448` (сокет слушает; трафик среза пока через `5447`).
- Торговля, квесты, выключатель «урон по своим».
- Отдельный рюкзак каждого игрока в `.places` / `.scop` (оболочка в сейв не пишется; вернувшийся получает актёра мира хоста).
- Lua `eDeath` на втором актёре — риск; bind пустой, но сторонние колбэки могут увидеть `CRemoteActor`.
