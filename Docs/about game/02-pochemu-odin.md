# Почему движок ждёт ровно одного актора

## Единственный указатель на графе

`CALifeGraphRegistry` хранит одно поле (`alife_graph_registry.h`, строка 54):

`CSE_ALifeCreatureActor* m_actor;`

Конструктор ставит его в 0. Списка акторов нет.

Запись происходит в `CALifeGraphRegistry::update` (`alife_graph_registry.cpp`, строки 49–57):

1. Если у объекта `m_bDirectControl == false`, функция выходит. У обычного объекта флаг по умолчанию true (`CSE_ALifeObject`, `xrServer_Objects_ALife.cpp`, строка 371). В false его явно ставят членам группы (`alife_simulator_base.cpp`, строка 166).
2. Если стоит `M_SPAWN_OBJECT_ASPLAYER`, указатель перезаписывается: `m_actor = smart_cast<CSE_ALifeCreatureActor*>(object)`.
3. Каст обязан удаться. Иначе `R_ASSERT2(..., "Invalid flag M_SPAWN_OBJECT_ASPLAYER for non-actor object!")`.
4. Проверки «указатель уже занят» нет. Последний объект с флагом и с `m_bDirectControl` становится актором графа.

`update` вызывается из `CALifeSimulatorBase::register_object` (`alife_simulator_base2.cpp`, строка 30) на каждой регистрации.

Дальше вся Зона читает этот один указатель:

- `setup_current_level` (строки 68–95) создаёт один `CALifeLevelRegistry` по `actor()->m_tGraphID` и вызывает `ai().load` для имени этого уровня. Второй загруженной карты в одном процессе эта функция не открывает.
- `CSE_ALifeDynamicObject::try_switch_online` / `try_switch_offline` (`alife_dynamic_object.cpp`, строки 160 и 180) меряют дистанцию от `graph().actor()->o_Position`.
- Лог переключения печатает ту же позицию (`alife_switch_manager.cpp`, строки 111 и 122).
- `change_level` читает пункт назначения в поля `graph().actor()` и при необходимости двигает объект `m_holderID` (`alife_update_manager.cpp`, строки 180–240).
- `jump_to_level` ищет путь от `graph().actor()->m_tGraphID` (строки 354–367).
- После загрузки сейва `VERIFY(graph().actor())` (`alife_storage_manager.cpp`, строка 228). Пустой указатель роняет проверку.
- Lua `alife():actor()` возвращает этот же указатель (`alife_simulator_script.cpp`, строки 372–375).

Пока `m_actor` пуст, `setup_current_level` не вызывается (`update`, строка 60: `if (m_actor && !m_level)`). Текущая карта появляется только после первого такого объекта.

## Почему id 0 — это актор

`CALifeUpdateManager::new_game` (`alife_update_manager.cpp`, строка 257) сначала резервирует id 0: `server().PerformIDgen(0x0000)`.

Потом `CALifeSimulatorBase::create` (строки 206–209):

- если `graph().actor()` ещё пуст и объект кастуется в `CSE_ALifeCreatureActor`, ему пишут `ID = 0` без нового запроса к генератору;
- каждый следующий объект, включая второй `CSE_ALifeCreatureActor`, получает `server().PerformIDgen(0xffff)` — свободный id.

Реестр объектов — `xr_map` по id (`alife_object_registry.h`, строки 22–26). Сохранение обходит карту по возрастанию id и пишет только корни (`ID_Parent == 0xffff`), детей — рекурсивно сразу за родителем (`alife_object_registry.cpp`, строки 29–84). Объект с id 0 оказывается первым в чанке.

Превью сейва на это опирается (`saved_game_wrapper.cpp`, строки 127–132):

- первый прочитанный объект обязан иметь `ID == 0` (`VERIFY`);
- он обязан приводиться к `CSE_ALifeCreatureActor` (`VERIFY`);
- здоровье в меню — `actor->get_health()`.

Загрузка возвращает каждому объекту его сохранённый id через `PerformIDgen(id)` и проверяет `VERIFY(id == (*I).second->ID)` (`alife_storage_manager.cpp`, строки 151–153). Двух объектов с одним id карта не держит: ключ реестра — id.

## `actor_tree()`

Не найдено в текущей версии движка. Поиск по `*.h` и `*.cpp` в `Engine\xray-monolith\src` совпадений не дал.

Ближайшие настоящие структуры:

- `CALifeObjectRegistry::m_objects` — вся Зона, ключ `ALife::_OBJECT_ID`.
- `CALifeGraphRegistry::m_objects` — вектор по вершинам игрового графа, в каждой вершине своя карта объектов. Сюда попадают объекты, пока они оффлайн (`graph().add` из `update`, если объект не прикреплённый предмет).
- `CALifeLevelRegistry` — объекты текущего уровня, уровень выбирается по вершине `m_actor`.
- `CSE_Abstract::children` — id предметов внутри владельца.

Оффлайн-обновление расписания пускает объект, только если `m_bDirectControl`, `used_ai_locations()` и объект не онлайн (`CSE_ALifeSchedulable::need_update`, `xrServer_Objects_ALife.cpp`, строки 1740–1743).

## Срез карты

Символа среза карты как сетевого или A-Life пакета не найдено в текущей версии движка.

Поиск `slice` в `src\xrGame` дал границы UI-текстур (`UITextureMaster`, `UIFrameLineWnd`) и параметры поедания у монстра (`eat_slice`). К путешествию актора это не относится.

Путешествие в этом движке — `CALifeUpdateManager::change_level` и `jump_to_level`, плюс клиентский уровень: `level_changer.cpp`, `CUIGameSP`. Один процесс держит один симулятор и один загруженный уровень (`ai().load` внутри `setup_current_level`). Остальные карты остаются вершинами игрового графа; их объекты лежат в `m_objects[vertex]` и переключаются дистанцией до единственного `graph().actor()`.

## `MSG_PLAYER_HIT`

Не найдено в текущей версии движка.

Удар — событие `GE_HIT` (`xrMessages.h`, строка 108). Статистический вариант — `GE_HIT_STATISTIC` (строка 180). Сервер на оба отвечает `game->AddDelayedEvent(..., GAME_EVENT_ON_HIT)` (`xrServer_process_event.cpp`, строки 145–155). Клиентское тело обрабатывает удар в `CEntityAlive::Hit`.
