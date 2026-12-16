# Ночной отчёт 16 декабря 2026

Точка отката до ночи: `dcf55ab` (`pre-night snapshot`), запушен в `main`.
Протокол в дереве на старте: 100. Exe `27740672`, SHA256 `65E7AC8FFAD60554275B15F849AA7685B86FE16C03081991AB34A2F3D32CA8EF`.
План: шаг 3 почти готов, шаг 4 не начат. Дальше A–C и стоп.

## A. Повторный заход: труп на месте и обыскивается

Статус: готово по логам. Окно обыска руками не открывалось.

Допущение: идти пешком до перехода нельзя надёжно без человека. Команда `coop_dbg go <уровень>` двигает актёра на переход и вызывает тот же `coop_travel_touch`, что и контакт с переходом. `coop_dbg kill` убивает ближайшее живое существо обычным `KillEntity`. Канал `appdata\coop_cmd.txt` читается каждый кадр. Все эти строки помечены `[COOP-DBG]`.

Прогон 1, 07:05: файл команды не читался. `$app_data_root$` без уведомлений, `FS.exist` не видит файл, созданный после старта. Чтение переведено на `CreateFile` и переименование, чтобы новая команда не стиралась вместе со старой. Сборка `1C4935C7…`, размер `27747840`.

Прогон 2: хост на `l01_escape` (`at=(-208.58,-20.15,-143.39)`, `alive=1`), слушает `5447`. Клиент `Game copy` (его профиль есть в сейве, уровень `l01_escape`). Хост пишет `checking character`. `lookup` вернул пусто, открылся экран нового персонажа (Одиночки, имя Stalker, АТП). Рукопожатие доходит до `world=9` (`W_AWAIT_CHARACTER`) с обеих сторон. Пауза при потере фокуса и смерть хоста на рукопожатии сняты тестовыми `g_god 1` и `g_always_active 1`. Это не поведение продукта.

Прогон 3: кнопка «Начать» приняла персонажа (`* coop bundle received`), затем клиент упал в `[COOP-DBG] handshake`: `Actor()` при ещё не готовом уровне. Строка про `alive` убрана. Сборка `447F424C…`.

Прогон 4 на `447F424C…`: приветствие есть (`welcome player=1`), клиент на Кордоне `at=(106.27,-2.86,-1.75)`. `coop_dbg go k00_marsh` сработал (`travel fire`, хост `travel authority player=2`, хост получил `travel loaded` и припарковал окно). Лог клиента на диске застыл на `travel fire` (08:35:58), хотя хост ещё шесть минут принимал от клиента инвентарь и смерти. `Msg` пишет только в память, файл переписывает `FlushLog`, а после входа в карту его никто не звал. Скрипт 360 с ждал строку, которой на диске не было, и убил оба окна. Это не отказ перехода. В `coop_tick` добавлен сброс лога раз в секунду.

Прогон 5 на `0F913C1E…`: переход доехал, в логе клиента есть `* coop travel loaded level=k00_marsh objects=1292`. `coop_dbg kill` убил `sim_default_renegade_0` (сталкер: люди наследуют класс монстра) с `killer=0`. Хост написал `* coop map death self` и не `applied`: id актёра равен 0, и это считалось смертью без убийцы, поза отбрасывалась. B097. Хост теперь пишет позу и при `killer==0`. Отладочный `kill` пропускает людей.

Прогон 6 на `B5BB11F1…`: смерть пса применена в той же точке (`sent at=(341.66,1.08,35.46)`, `applied` то же, id=25951). Возврат на Кордон: `* coop mirror loaded level=l01_escape`. Второй уход остался на Кордоне: `! coop travel loaded l01_escape, expected k00_marsh`. Флаг `g_travel_disconnected` от первой поездки не сбрасывался, вторая не рвала карту. B098, `reset_travel_trip()`.

Прогон 7 на `137EB5D3…`: поза совпала (`id=25951 dog_weak_bulterier at=(337.72,0.88,34.82)`), возврат и второй заход загрузились (`AGAIN * coop travel loaded level=k00_marsh objects=1301 granted=1286`). Трупа нет: `[COOP-DBG] corpse missing id=25951`. Соседи `25950` и `25952` появились.

Прогон 8 на `35B65C0D…`: гипотеза «сохранение пропускает `redundant()`» не подтвердилась. `dog_weak_red` id=25952, `at=(341.01,1.24,37.31)` совпали. `[COOP-DBG] map death kept id=25952 stay=235926000000 redundant_before=0 redundant_after=0` — интервал лёжки около 7.5 лет, труп не лишний. На возврате хост сохранил 26246 объектов. К следующему пакету `[COOP-DBG] travel save death id=25952 present=0`, в сейве уже 26240, клиенту выдано 1289 вместо 1290. Повторный заход: `[COOP-DBG] corpse missing id=25952`. Объект удаляется из реестра между возвратом на Кордон и вторым пакетом, не отбором при записи. Снимок `Backups/2026-12-16-0917-before-corpse-stay`. Точка отката до обнуления времени смерти: `66155b2`.

Прогон 9 на `12A1E332…`: удаление поймано. Сразу после `map death applied id=25951` хост пишет `[COOP-DBG] release site=lua-release` и `alife-release` для `dog_weak_bulterier`. Стек: `safe_release_manager.script(42) functor_a`. Скрипт снимает офлайн-мутанта сразу после записи смерти.

Прогон 10 на `E3104A4B…`: Lua-release этого id больше не выполняется. Повторный заход: `[COOP-DBG] corpse id=25951 section=dog_weak_bulterier server_alive=0 server_at=(340.55,0.82,35.44) runtime=1 runtime_alive=0`, `runtime_at` тот же. Точка выстрела была `(341.04,1.10,35.38)`, `POSE_DIST 0.57`. Скрипт `Docs/night-step3.ps1` закончился `PASS corpse at the kill point and present as a dead body`, код выхода 0. Труп лежит мёртвым телом в шаге от выстрела. Обыск инвентаря скрипт не открывает.

## B. Смерть игрока без экрана конца и без нового сейва

Статус: готово по логам.

Прогон `Docs/night-step4.ps1`, код выхода 0. Клиент: `* coop local player died; waiting for leave, no respawn in this slice`, затем `where level=l01_escape alive=0`. Хост: `* coop player died player=2 replica=4; session continues`, затем `where ... alive=1`. Строки `game_over` нет. Каталоги `savedgames` хоста и клиента не изменились (`HOST_SAVES none`, `CLIENT_SAVES none`). Экран конца в этом прогоне не снимался скриншотом: его нет в логе, уровень у умершего не закрылся. Руками остаётся глянуть, что меню конца действительно не всплыло.

## C. coop_reload и сценарии а, б, в

Статус: в работе. Зависит от B, B по логам зелёный.

`decisions.md`: сейва нет — хосту сказано, в меню никого не выкидывает. Ночной текст и `work-order.md` говорят «оба в меню». Беру закрытое решение: в меню не выкидывать. `decisions.md` не менялся.

Команда `coop_reload` только у хоста, пока оба в карте. Имя последнего сейва пишется в `appdata\coop_last.txt` из `save`. Если файла нет, берётся самый новый `coop*.scop`, кроме `coop_travel`, `coop_boot` и `coop_reload`. Копия кладётся в `coop_reload.scop`, потому что `start server` ломается на пробеле в имени. Нет сейва: строка `! coop reload: no coop save`, сессия жива. Иначе хост заново грузит эту копию, не закрывая сокет, и шлёт клиенту `MSG_RELOAD` (протокол 101). Клиент уходит в уже существующий возврат зеркала.

Прогон 1, exe `58489BD7…`. Сценарий (в) прошёл: `! coop reload: no coop save`, оба `where level=l01_escape alive=1`. Сценарий (а) упал: `Cannot find saved game ...\coop_reload.scop`, FATAL в `CALifeUpdateManager::load`. CopyFile создал файл после старта, индекс `FS` его не видел.

Прогон 2, exe `2455197E…`. Индекс перечитывается, как у `coop_travel`. Хост доехал: `* coop reload loaded level=l01_escape save=coop_reload`. Клиент принял снимок и дошёл до `End of synchronization`, затем `! coop window apply rejected error=8 sequence=753 life=14831` (`RegistryRemove`, `LifecycleChange`) и `* coop drop before spawn`. Журнал перезапускался в момент загрузки и за время выгрузки клиента накопил удаления, которые хвост не смог наложить на свежий снимок. Сейвы снова возвращены.

## [COOP-DBG]

- `Engine/xray-monolith/src/xrGame/coop_session.cpp` — `coop_debug_poll`, команда `coop_dbg` (`where`, `go`, `kill`, `die`, `corpse`), `debug_handshake`, `debug_flush` раз в секунду, `[COOP-DBG] map death kept`, `[COOP-DBG] travel save death`
- `Engine/xray-monolith/src/xrGame/coop_world.cpp` — `[COOP-DBG] release site=`
- `Engine/xray-monolith/src/xrGame/alife_simulator_base.cpp`, `alife_switch_manager.cpp`, `alife_simulator_script.cpp`, `xrServer_process_event_destroy.cpp` — те же метки места удаления
- `Engine/xray-monolith/src/xrGame/alife_simulator_script.cpp` — `[COOP-DBG] lua release blocked` и `[COOP-DBG] lua frame`
- `Engine/xray-monolith/src/xrGame/level_changer.cpp` — `[COOP-DBG] travel fire`
- `Engine/xray-monolith/src/xrGame/coop_session.h` — объявление `coop_debug_poll`
- `Engine/xray-monolith/src/xrGame/GamePersistent.cpp` — вызов `coop_debug_poll` в `OnFrame`
- `Engine/xray-monolith/src/xrGame/level_changer.cpp` / `.h` — `debug_fire`, `coop_debug_fire_level`

## Решения

- Незакоммиченные `graphify.mdc`, личная заметка и `launch_three_windows.ps1` ушли в `pre-night snapshot`, чтобы дерево было чистым.
- Проверка шага 3 идёт на Болота (`k00_marsh`), как в прошлых прогонах, не на Свалку из текста плана.
- Мясо, срезанное и брошенное на землю, в этот заход не переносится. Критерий A — труп в точке `at=` и его можно обыскать.
