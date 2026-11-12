# Промпт для разработчика

Скопируйте от линии «НАЧАЛО» до линии «КОНЕЦ» включительно.

---

НАЧАЛО

Цель. Сделать кооператив поверх чистого xray-monolith (ветка `all-in-one-vs2022-wpo`, дерево `Engine\xray-monolith`) с нуля. Одиночная игра остаётся на сегодняшнем пути. Ванильный сейв по-прежнему содержит один объект id 0 класса `CSE_ALifeCreatureActor`. Не опирайся на имена, которых в этом движке нет.

Источник фактов — только исходники движка. Ниже карта уже сверена с файлами. Если символ в дереве отсутствует, он помечен как не найденный. Не выдумывай `actor_tree()`, `MSG_PLAYER_HIT`, пакет «срез карты» и класс `CSE_ALifeCreatureRemoteActor`: в текущей версии движка их нет.

## Как движок представляет актора

Сервер: `CSE_ALifeCreatureActor` (`xrServer_Objects_ALife_Monsters.h:325`). Базы: `CSE_ALifeCreatureAbstract`, `CSE_ALifeTraderAbstract`, `CSE_PHSkeleton`. Поля позы: `mstate`, `accel`, `velocity`, `fRadiation`, `weapon`, `m_u16NumItems`, `m_holderID`, `m_AliveState`, `m_DeadBodyData[1024]`. `can_save()==true`. `add_online`/`add_offline` сразу зовут методы торговца (`alife_creature_abstract.cpp:36`). `UPDATE` пишет живое `m_AliveState` при `m_u16NumItems==1`, иначе блок костей трупа.

Клиент: `CActor` (`Actor.h:73`), наследник `CEntityAlive`, сам грузит `CInventoryOwner`. `cast_actor()` возвращает `this` (`Actor.h:105`). Глобал `CActor* g_actor` (`Actor_Network.cpp:58`). `Actor()` разрешён только при `GameID()==eGameIDSingle` и требует живой `g_actor` (`Actor_Network.cpp:60`). `g_actor=this` в `net_Spawn` только при обоих флагах `M_SPAWN_OBJECT_LOCAL` и `M_SPAWN_OBJECT_ASPLAYER` (`Actor_Network.cpp:526`). На сервере `net_Spawn` сам ставит `M_SPAWN_OBJECT_LOCAL`. Сброс `g_actor` в `net_Destroy`, если указатель равен `this`.

Флаг игрока: `M_SPAWN_OBJECT_ASPLAYER = (1<<3)` (`xrMessages.h:276`). Он же делает объект `CurrentEntity` (`Level_network_spawn.cpp:138`) и `CL->owner` (`xrServer_process_spawn.cpp:119`, `xrServer_CL_connect.cpp:37`). Нелокальный `Spawn_Write` оба флага срезает, локальный (сейв) оставляет (`xrServer_Object_Base.cpp:213`).

Фабрика: `ADD_MP(CActor, CActorMP, CSE_ALifeCreatureActor, CSE_ActorMP, CLSID_OBJECT_ACTOR, "actor")` (`object_factory_register.cpp:235`). `CSE_ActorMP` наследует `CSE_ALifeCreatureActor`. Это не второй тип центра графа.

Четыре разных «актора», все одиночные: `graph().actor()` (сервер симулятора), `g_actor` (клиент single), `CurrentEntity` (камера), `CL->owner` (владелец на сервере).

## Почему на графе ровно один

`CALifeGraphRegistry::m_actor` — один указатель (`alife_graph_registry.h:54`). `update` (`alife_graph_registry.cpp:49`): при `!m_bDirectControl` выход; при флаге игрока `m_actor = smart_cast<CSE_ALifeCreatureActor*>`, иначе assert «Invalid flag M_SPAWN_OBJECT_ASPLAYER for non-actor object!». Занятость указателя не проверяется: побеждает последний. `update` зовётся из `register_object` (`alife_simulator_base2.cpp:30`). `m_bDirectControl` по умолчанию true.

От этого указателя зависят: единственный `CALifeLevelRegistry` и единственный `ai().load` (`setup_current_level`, строки 68–95), дистанция онлайн/оффлайн (`alife_dynamic_object.cpp:160` и `:180`), `change_level` (`alife_update_manager.cpp:180`), `jump_to_level` (строка 354), `VERIFY(graph().actor())` после загрузки (`alife_storage_manager.cpp:228`), Lua `alife():actor()` (`alife_simulator_script.cpp:372`).

Id. `new_game` делает `PerformIDgen(0x0000)` (`alife_update_manager.cpp:257`). Первый `CSE_ALifeCreatureActor` при пустом `graph().actor()` получает `ID=0`, остальные объекты — `PerformIDgen(0xffff)` (`alife_simulator_base.cpp:206`). Реестр — `xr_map` по id. Сейв пишет корни по возрастанию id (`alife_object_registry.cpp:61`). Превью требует: первый объект, id 0, каст в `CSE_ALifeCreatureActor`, здоровье `get_health()` (`saved_game_wrapper.cpp:127`). Загрузка: `PerformIDgen(saved id)` и `VERIFY` тот же id (`alife_storage_manager.cpp:151`).

`actor_tree()` — не найдено. Есть реестр по id, карты объектов по вершинам графа, один реестр текущего уровня, вектор `children`.

Срез карты — не найдено (поиск `slice` даёт только UI и `eat_slice` монстра). `MSG_PLAYER_HIT` — не найдено. Удар — `GE_HIT` / `GE_HIT_STATISTIC`.

## Что движок ждёт по блокам

A-Life. Центр один. Второй объект с флагом игрока подменяет центр. Второй `CSE_ALifeCreatureActor` без флага в реестр встаёт обычным id и центр не двигает, но пузырь онлайна вокруг него не строится.

Реестр. Несколько существ допустимы. «Один актор» обеспечивают `m_actor`, `g_actor`, один `CL->owner` на флаг игрока и превью сейва.

Id. Один `CID_Generator` на `xrServer`, потолок 16 бит. Отдельного id сессии нет. `g_actor->ID()` — id серверного тела. Два симулятора оба займут id 0.

ИИ. `CActor::Load` ставит `STYPE_VISIBLEFORAI` и снимает `STYPE_REACTTOSOUND` (`Actor.cpp:369`). Сталкер отсекает объекты без бита (`ai_stalker_events.cpp:150`). Прицел в голову игрока сравнивает цель с `g_actor` (`sight_manager_target.cpp:55`). `ParentIsActor` — любой `cast_actor()` (`HudItem.cpp:1007`), камера следом из `Actor()`.

PvP как режим single не существует. Урон — `GE_HIT` по id. `CActor::Die` в single роняет активный слот и убирает прочие слоты и пояс в рюкзак (`Actor.cpp:867`). `Actor()` вне single запрещён.

Инвентарь. Сервер: `children` и `ID_Parent` (`attach`/`detach`). Клиент онлайн: `CInventory`. `CInventoryOwner::net_Spawn` в single требует торговца и профиль (`InventoryOwner.cpp:126`). Оффлайн детей снова зовёт `PerformIDgen(item_id)` (`alife_trader_abstract.cpp:263`).

Смерть. `CEntityAlive::Hit` → условие; в single `FightRegister` и `ATTACK` по id. `Die` → `KILL`, Lua `eDeath`, `GE_ASSIGN_KILLER`, `character_physics_support()->in_Die()`. Сервер пишет `set_killer_id`. Смены `m_actor` на смерти нет.

Уход клиента. `OnCL_Disconnected`: если клиентов больше одного и ушёл не локальный — миграция сущностей с `owner==CL`; иначе уничтожение всех сущностей (`xrServer_CL_disconnect.cpp:32`).

Переход. Едет только `graph().actor()` плюс держатель `m_holderID`. Одна загруженная карта на процесс.

Save/load. Локальный `Spawn_Write` сохраняет флаг игрока. При загрузке поздний объект с этим флагом переписывает `m_actor`, обход регистрации идёт по возрастанию id.

Lua. `alife():actor()` — серверный центр. `level.debug_actor` кастует `CurrentEntity` и ругается на `level.actor`. Скрипты читают один `db.actor`. Присваивания `db.actor=` в открытых скриптах движка и в C++ не найдено.

## Архитектура

Локальный игрок процесса, который считает карту, остаётся `CActor` + `CSE_ALifeCreatureActor` с обоими флагами. `graph().actor()`, `g_actor`, `CurrentEntity` и id 0 в новом общем сейве — про него одного, в смысле «один объект 0 на файл».

Чужой игрок:

- серверный класс с базами существа, торговца и скелета, без наследования от `CSE_ALifeCreatureActor`, без `M_SPAWN_OBJECT_ASPLAYER`;
- клиентский класс от `CEntityAlive` и `CInventoryOwner`, без `cast_actor()` в себя, с `STYPE_VISIBLEFORAI`, без записи в `g_actor` и без `SetEntity`.

HP, смерть и карманы пишет процесс, на чьей загруженной карте тело онлайн. Остальные процессы повторяют позу и не вызывают у копии `switch_*`, `PerformIDgen` и второй `GE_HIT`. В одном процессе второй `ai().load` движок не делает: вторая карта — другой процесс со своим симулятором, а общий реестр ведёт один сервер.

Id чужого тела выдаёт генератор общего сервера через `PerformIDgen(0xffff)`. Id 0 не занимать. Загрузка обязана вернуть сохранённые id теми же числами.

Удар — штатный `GE_HIT` на сервере владельца. Рагдолл — `in_Die()` там, где тело онлайн, плюс скелетный UPDATE. Расклад смерти задать у нового класса явно: на землю активный предмет, остальное остаётся детьми. Уход — уничтожение одного id и его детей, не `OnCL_Disconnected` ветка «стереть все entities».

`alife():actor()`, `Actor()` и потребители `db.actor` не переключать на чужое тело.

## Порядок

1. Серверный класс и секция фабрики, отдельная от `"actor"`.
2. Клиентский класс без `g_actor`.
3. Регистрация так, чтобы `graph().actor()` не менялся.
4. Id: 0 остаётся прежним актором сейва, чужой берёт свободный.
5. Запрет switch на копиях, обычный онлайн у владельца.
6. `GE_HIT`, смерть, расклад карманов, рагдолл — один раз, на владельце.
7. Дети инвентаря только на сервере владельца.
8. Отношения по id существа, не через `graph().actor()`.
9. Уход одним `entity_Destroy`.
10. Lua/UI: имя и запрет диалога на объекте нового класса; центр Зоны скриптам не подменять.
11. Проверка одиночной игры: новая игра, старый сейв, `change_level`, смерть своего актора, ИИ видит своего актора, превью здоровья id 0.

## Риски, которые нельзя обойти молча

- Последний объект с флагом игрока забирает `m_actor` и вместе с ним уровень, пузырь, переход, автосейв.
- Наследник `CSE_ALifeCreatureActor` каст в `update` проходит.
- Дистанция оффлайна всегда от одного `graph().actor()`.
- Превью сейва и `VERIFY(object->ID==0)` завязаны на один актор id 0.
- Два генератора двух процессов оба резервируют 0; общий чанк из двух таких реестров движок не грузит.
- Любой `CActor` делает `ParentIsActor` истинным, а `Actor()` остаётся одним.
- Повторный `GE_HIT` по копии списывает HP дважды.
- `OnCL_Disconnected` в одиночном случае стирает мир.
- Оффлайн-копия с `m_bDirectControl` и `used_ai_locations()` начнёт жить чужим A-Life и повторно резервировать id детей.
- `actor_tree`, `MSG_PLAYER_HIT` и срез карты в этой версии отсутствуют. Не ссылайся на них как на API движка.

КОНЕЦ
