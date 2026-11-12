# Как движок представляет актора

Актор — это пара. Серверная сущность живёт в симуляторе A-Life и в `xrServer`. Клиентский объект живёт в уровне, рисуется, носит инвентарь и принимает урон.

## Сервер: `CSE_ALifeCreatureActor`

Объявление: `Engine\xray-monolith\src\xrServerEntities\xrServer_Objects_ALife_Monsters.h`, строка 325.

Базы, в этом порядке:

- `CSE_ALifeCreatureAbstract` — здоровье, команда/сквад/группа, `used_ai_locations() == true` (строка 1182 того же cpp).
- `CSE_ALifeTraderAbstract` — профиль персонажа, деньги, дети-предметы, `add_online` / `add_offline`.
- `CSE_PHSkeleton` — состояние физики живого тела и блок костей мёртвого.

Свои поля: `mstate`, `accel`, `velocity`, `fRadiation`, `weapon`, `m_u16NumItems`, `m_holderID`, `m_AliveState`, `m_BoneDataSize`, `m_DeadBodyData[1024]`.

`can_save()` возвращает true. `natural_weapon()` и `natural_detector()` возвращают false.

Конструктор (`xrServer_Objects_ALife_Monsters.cpp`, строки 1431–1443) читает visual из секции, обнуляет число предметов и радиацию, ставит `m_holderID = u16(-1)`.

`add_online` / `add_offline` (`alife_creature_abstract.cpp`, строки 36–45) сразу зовут те же методы торговца. Отдельной логики «я актор» там нет: онлайн и оффлайн идут как у любого `CSE_ALifeTraderAbstract`.

`UPDATE_Read` / `UPDATE_Write` (строки 1524–1604) пишут состояние движения и один из двух физических хвостов:

- `m_u16NumItems == 0` — хвоста нет;
- `m_u16NumItems == 1` — живое состояние `m_AliveState`;
- иначе — блок костей трупа в `m_DeadBodyData`. В чтении этого хвоста есть `Msg("A mi ni hera tut ne chitaem ...")`.

Фабрика (`object_factory_register.cpp`, строка 235):

`ADD_MP(CActor, CActorMP, CSE_ALifeCreatureActor, CSE_ActorMP, CLSID_OBJECT_ACTOR, "actor")`

Рядом есть мультиплеерные наследники `CActorMP` (`actor_mp_client.h`) и `CSE_ActorMP` (`actor_mp_server.h`). `CSE_ActorMP` наследует `CSE_ALifeCreatureActor` и добавляет `actor_mp_state`. Путь Anomaly в одиночной игре — `eGameIDSingle`. `Actor()` этот режим проверяет жёстко (см. ниже).

`CSE_ALifeCreatureRemoteActor` — не найдено в текущей версии движка.

## Клиент: `CActor`

Класс: `Engine\xray-monolith\src\xrGame\Actor.h`, строка 73. База — `CEntityAlive`. Дополнительно актор сам является `CInventoryOwner` (загрузка зовётся из `CActor::Load`).

`cast_actor()` (`Actor.h`, строка 105) возвращает `this`. Любой объект класса `CActor` проходит эту проверку.

Глобальный указатель `CActor* g_actor` объявлен в `Actor_Network.cpp`, строка 58, и снаружи через `Actor.h`, строка 920.

`CActor* Actor()` (`Actor_Network.cpp`, строки 60–66):

- `R_ASSERT2(GameID() == eGameIDSingle, ...)` — вызов разрешён только в одиночной игре;
- `VERIFY(g_actor)` — указатель обязан быть живым;
- возвращает `g_actor`.

Кто записывает `g_actor`: `CActor::net_Spawn` (`Actor_Network.cpp`, строки 526–532).

1. На сервере у серверной сущности принудительно ставится `M_SPAWN_OBJECT_LOCAL`.
2. `g_actor = this` выполняется только если стоят оба флага: `M_SPAWN_OBJECT_LOCAL` и `M_SPAWN_OBJECT_ASPLAYER`.

Кто стирает: `CActor::net_Destroy` (строка 763) делает `g_actor = NULL`, только если `g_actor == this`.

`M_SPAWN_OBJECT_ASPLAYER` — бит `(1 << 3)` в `xrMessages.h`, строка 276.

Тот же флаг на клиенте уровня делает объект текущим (`Level_network_spawn.cpp`, строки 138–158): `SetControlEntity(O)` и `SetEntity(O)`. Предыдущий `CurrentEntity` получает `On_B_NotCurrentEntity`.

На сервере флаг назначает владельца клиента (`xrServer_process_spawn.cpp`, строки 119–123): `CL->owner = E`. При выдаче спавна подключающемуся клиенту то же самое делает `Perform_connect_spawn` (`xrServer_CL_connect.cpp`, строки 37–39) и подставляет имя из `CL->ps->getName()`.

Чужому клиенту флаг в пакете спавна срезается. `CSE_Abstract::Spawn_Write` (`xrServer_Object_Base.cpp`, строки 213–217): локальная запись добавляет `M_SPAWN_OBJECT_LOCAL`, нелокальная вычищает и `M_SPAWN_OBJECT_LOCAL`, и `M_SPAWN_OBJECT_ASPLAYER`.

В одиночной игре флаг живёт в самом объекте (спавн уровня и сохранение). Отдельного «создать второго игрока» в `game_sv_single.cpp` нет. Явная установка флага в одиночном коде нашлась в `xrServer_perform_sls_default.cpp`, строка 69, на пути дизайнерского ключа. В мультиплеере флаг ставит `game_sv_mp.cpp`, строка 584.

## Здоровье и карманы на этой паре

Здоровье клиентского тела считает `CEntityAlive` через `CEntityCondition`. У актора условие — `CActorCondition`, доступ `CActor::conditions()` (`Actor.h`, строки 914–917). Серверное число здоровья лежит в базе существа и читается `get_health()`. Превью сейва берёт именно его.

Карманы на сервере — вектор `children` и `ID_Parent` у предметов. На клиенте, когда объект онлайн, это `CInventory` у `CInventoryOwner`. В одиночной игре `CInventoryOwner::net_Spawn` (`InventoryOwner.cpp`, строки 126–133) требует `CSE_ALifeTraderAbstract` и непустой `character_profile()`. Актор этот каст проходит, потому что торговец — его вторая база.

## Что движок считает «тем самым» актором

Одновременно существуют четыре одиночных указателя, и это разные вещи:

| Указатель | Тип | Где |
|---|---|---|
| `CALifeGraphRegistry::m_actor` | `CSE_ALifeCreatureActor*` | серверный симулятор, вся Зона |
| `g_actor` / `Actor()` | `CActor*` | клиент текущего уровня, только single |
| `Level().CurrentEntity()` / `CurrentControlEntity()` | `CObject*` | камера и управление |
| `xrClientData::owner` | `CSE_Abstract*` | сервер, «чьё это тело» |

`graph().actor()` выставляет `CALifeGraphRegistry::update`. `g_actor` выставляет `CActor::net_Spawn`. Совпадают они только когда у одной сущности стоят оба флага и клиент её заспавнил.
