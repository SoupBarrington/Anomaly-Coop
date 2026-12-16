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

Статус: не получилось. Код откатился. Сценарий (в) по логам зелёный и тоже откатился вместе с остальным, потому что без (а) и (б) команда не готова.

`decisions.md` (закрыто, не менялся): сейва нет — хосту сказано, в меню никого не выкидывает. Ночной текст и `work-order.md` говорят «оба в меню». В прогоне взято закрытое решение.

Прогон 1, exe `58489BD7…`, коммит `6f2c9fe`. Сценарий (в): `! coop reload: no coop save`, оба `where level=l01_escape alive=1`. Сценарий (а): `boar_strong` id=26964, клиент умер, хост `* coop reload starting file=night.scop` и `* coop reload unloading`, затем `Cannot find saved game ...\coop_reload.scop` и FATAL в `CALifeUpdateManager::load` строка 307. CopyFile создал файл после старта, индекс `FS` его не видел.

Прогон 2, exe `2455197E…`, коммит `17c5ce2`. Индекс перечитывается тем же `flNeedRescan`, что у `coop_travel`. Хост доехал: `* coop reload loaded level=l01_escape save=coop_reload`. Клиент принял снимок до `End of synchronization`, затем `! coop window apply rejected error=8 sequence=753 life=14831` (удаление из реестра, смена жизненного цикла) и `* coop drop before spawn`. Журнал перезапускался сразу при загрузке и за время выгрузки клиента накопил записи, которые хвост не наложил на снимок.

Прогон 3, exe `DA53B739…`, в коммит не входил. Журнал начинался только когда клиент уже выгрузился и прислал `MSG_MIRROR_READY`. Хост снова загрузил Кордон. Клиент снова дошёл до снимка (`snapshot bindings observed=27703`) и оборвался на хвосте: `! coop initial_poses rejected reason=verify_shell life=23557`, `! coop window completion rejected error=9 sequence=877 life=0`, `! coop unexpected CJR2 frame 27`, `* coop drop before spawn`. Расхождение позы оболочки крошечное (`rotation_error=0.00053`). Гипотеза: после новой загрузки мира старый журнал нельзя просто закончить и начать заново. Снимок уходит, а хвост, который пишется, пока клиент грузит карту, не совпадает с этим снимком. Обычный возврат зеркала работает, потому что журнал там не рвётся.

Сценарии (а) и (б) до проверки трупа не дошли. Три попытки исчерпаны. Коммиты `6f2c9fe` и `17c5ce2` отменены `0f3c12d` и `e2956cf`, без переписывания истории. Протокол снова 100. Exe во всех трёх `bin` возвращён к `E3104A4B…` (сборка пунктов A и B).

Сейвы `coop*.scop` на время прогонов уезжали в `Backups/2026-12-16-night-saves-hold` и возвращены. `coop_last.txt` снова `coop - quicksave_6`. В `Game\appdata\savedgames` остались созданные прогоном `coop_reload.scop` и новый `coop_boot_*.scop`. Пользовательские сейвы не удалялись.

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
- Пункт C без сейва не выкидывает в меню. Так записано в `decisions.md`. Ночной текст «оба в главном меню» не выполнялся.
- Проверка шла на Кордоне, без перехода. Убийство — `coop_dbg kill` у хоста, смерть — `coop_dbg die` у клиента. Это тот же `KillEntity`, что и в игре.
- Откат пункта C оставляет рабочими A и B. Команды `coop_reload` в дереве больше нет.

## Итог

Текущий пункт плана — шаг 4, команда `coop_reload`. Пункты A и B по логам готовы. Пункт C не получился и откачен. Одна жизнь, Азазель, возрождение, управляющее зеркало и выброс не начинались.

Руками ещё стоит проверить: обыск трупа после повторного захода (A) и что экран конца не появляется (B). В логах трупа-тела и строки `game_over` нет, уровень умершего не закрывался.

Последний рабочий коммит продукта: `ac441e9` (`step4-B: death leaves the session running and writes no save`). К нему и откатываться, если сборка после этой ночи ведёт себя не так. Exe `E3104A4BDE827C19B579B41E2F9E5A4A56E3125239B1D1AE4BFF107CAF97F7BD`.
