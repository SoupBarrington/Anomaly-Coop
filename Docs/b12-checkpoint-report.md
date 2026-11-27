# B1.2.2 — граница save и привязка файлов, первый подшаг

17 ноября 2026. Реализован формат checkpoint и исследован фактический путь сохранения. **B1.2.2 целиком не завершён**: сбор успешных мутаций, согласованная граница и передача нового envelope ещё не подключены. Установленный protocol=10/common_world=0 не менялся; повторная игровая приёмка не требуется.

## Карта зависимостей и фактический порядок

1. `xrEngine/device.cpp`: `FrameMove → seqFrame.Process` исполняется до освобождения `mt_csEnter` для текущего `seqParallel/seqFrameMT`. В конце предыдущего кадра основной поток возвращает этот lock; предусмотрен последовательный fallback. Это отделяет обычный co-op tick от этой группы параллельных задач, но не является универсальным lock всех внешних worker-потоков.
2. `xrGame/GamePersistent.cpp::OnFrame → coop_tick`; `coop_session.cpp`, ветка `W_SNAPSHOT`, вызывает `coop_world_snapshot` синхронно. Это подходящее место границы кадра, но ещё не доказательство атомарного save.
3. `coop_world.cpp::coop_world_snapshot` устанавливает capture_registry, **до save** классифицирует domains, затем вызывает `CALifeStorageManager::save(NET_Packet&)`.
4. `alife_storage_manager.cpp`: `prepare_objects_for_save → ClientSend → ClientSave`; затем `save(name)` вызывает Lua `CALifeStorageManager_before_save`, сериализует header/time/spawns/objects/registry и вызывает Lua after-save.
5. `Level_network.cpp::ClientSave → Objects_net_Save → CGameObject::net_Save`: для каждого runtime-объекта вызываются native save и **CScriptBinder::save**. В direct-connect отправка M_SAVE_PACKET идёт синхронно в `xrServer::OnMessage`; это не убирает callbacks между сериализациями объектов.
6. Архивный `alife_storage_manager.script::CALifeStorageManager_before_save` вызывает `SendScriptCallback("save_state", m_data)` и записывает `.scoc` **до** сериализации ALife-объектов. В Game нет loose override этого скрипта. Текущие bind_monster/save_state записывают логику в m_data и могут создать pstor; bind_item/save — пустой. Это не доказывает чистоту всех подписчиков save_state.
7. `alife_object_registry.cpp::save` пишет Spawn_Write/UPDATE_Write каждого объекта, потом `coop_world_saved_object` фиксирует COI2 и рекурсивно обходит детей. Сам `coop_world_saved_object` не является событием мутации и не должен увеличивать journal sequence.
8. `coop_world_snapshot` читает файлы, очищает capture vectors и вызывает `coop_world_cleanup`. После отправки `WORLD_END` сессия делает `Pair::clear`. Журнал и будущий checkpoint передачи должны иметь отдельный жизненный цикл.

## Вывод о согласованности

Нельзя взять sequence после save и объявить все три файла состоянием этого номера: runtime-пакеты, script-state и ALife-state записываются на разных фазах с Lua-вызовами между ними. Если callback изменит уже сериализованный объект, получается смешанный снимок. Это **обнаруженный риск по графу вызовов, а не подтверждённый игровой сбой**. Аналогично domains, рассчитанные до callbacks, требуют проверки против фактического состава сохранённых объектов.

Следующий шаг должен учитывать завершённые мутации выбранных классов до начала снимка и в save-callbacks. Для первой версии предпочтителен отказ/переснимок при мутации внутри захвата, а не выдача смешанного снимка. Проверка равенства sequence до/после допустима только после доказанного покрытия этих мутаций; пока она ничего не доказывает. Одного опроса полей до/после недостаточно для изменения A→B→A. Нельзя решать это глобальным подавлением callback-мутаций у хоста: это меняет игровой мир и одиночный save.

Отдельно проверить физику: в `PHWorld.cpp::OnFrame` выполняется FrameStep, а прямые Step/StepTouch возможны из активации и inventory-кода. Утверждение «обычный seqParallel не идёт одновременно» не исключает reentrant физический шаг из callback. При подключении импорта нужен явный владелец физики dog_weak/medkit.

## Реализованный компонент

`coop_world_checkpoint.h` переиспользует Scope wire и существующий Pair manifest. Формат `CWC1`: magic 4 + Scope 16 + snapshot_id 8 + base_sequence 8 + прежний manifest трёх файлов 66 = **102 байта**. Это проект формата B1.2, а не новая версия активного протокола.

Checkpoint связывает Scope, непустой snapshot_id, base_sequence (0 допустим), basename, размеры и CRC всех трёх файлов. Объект одноразово заполняется capture/decode; ошибка не публикует частично валидные metadata. begin_files допускает только пустой приёмник; Pair сохраняет имеющиеся проверки порядка чанков, размеров и CRC. matches пересчитывает manifest по фактическим файлам и требует точного checkpoint. CRC служит проверкой целостности, не криптографической аутентификацией.

Компонент не доказывает atomic capture, завершение загрузки или разрешение MirrorReady. При будущей интеграции вызывающий код должен отдельно проверить назначенный Scope/роль, snapshot_id текущей попытки, полный Pair, успешную загрузку и ACK верхней границы catch-up. Отправитель может проверять исходный Pair до установки complete; поэтому matches не подменяет проверку complete на клиенте.

## Проверки и установка

`Docs/test-b12.ps1`: MSVC C++17 `/W4 /WX`, **193 journal + 147 checkpoint = 340 проверок PASS**. Проверены roundtrip, реальные чанки трёх файлов, подмена каждого файла/длины/имени, чужой Scope/id/base, все усечённые длины envelope, лишний байт, null, неверный magic, нулевые обязательные поля, повторное decode/capture и непустой приёмник. Стенд включает исходный header.

До создания header: `Backups/2026-11-17-114122-before-b12-checkpoint/MANIFEST.txt`, ABSENT. Старые Engine-файлы, игровые exe и скрипты не изменялись. До wire-интеграции нельзя повышать protocol или объявлять B1.2.2 готовым.
