# Модули правки

Короткая карта только нашего кода. Остальная Anomaly здесь не описана. Если нужно «где сокет», «где очередь на карту», «где чужой игрок» — смотреть сюда, не рыть дерево.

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
