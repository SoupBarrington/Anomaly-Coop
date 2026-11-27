# B1.2.2 — восстановление uses/condition через bind_item

19 ноября 2026. Воспроизведено отставание Lua-кэша. Исправленный скрипт установлен в три копии; exe прежний, protocol=10/common_world=0/atomic=0. Игровая приёмка завершена 19 ноября, 22:37.

## Воспроизведение

Docs/tests/test-b12-item-roundtrip.py загружает целиком настоящий bind_item.script и запускает его в штатном minilua. Классы/объект/callback registry/config и сериализация таблиц моделируются: глубокая копия вместо marshal, реальные native save-пакеты и файловая загрузка здесь не исполняются. Источник и SHA256 печатаются в каждом прогоне. Идентифицирован именно loose bind_item из Game, а не извлечённая архивная версия alife_storage_manager.

До правки SHA256 240DB346E2BF93DB835A8495F9B611CF619A85AD781CAF35E0137A2509162928: update запоминает 2 использования, runtime меняется на 1, binder save + save_state сохраняют 2; после load/первого update вновь 2. Для отдельного degradable fixture .9 -> .25 аналогично возвращается .9. Старый сценарий подтвердился 16 проверками. Медицинский config из .graphify-build/b0-configs содержит medkit max_uses=2; classification в стенде задана явно. Condition-сценарий использует отдельный синтетический degradable section, не утверждает, что medkit проходит ветку elseif degradable.

## Исправление

item_binder:save при USE_MARSHAL обновляет item_uses либо item_condition текущим getter, если первый update уже завершён и объект не common mirror. Исходная классификация multiuse/elseif degradable сохранена. До first_update данные ещё могут ожидать восстановления, поэтому кэш не затирается дефолтным runtime. Динамический coop.is_mirror_object и latched coop_mirror оба учитываются. Нет gameplay setters, изменения packet layout, регистрации новых callbacks или обхода mirror guards.

Порядок движка проверен по исходникам: CALifeStorageManager::save(packet) вызывает prepare_objects_for_save; ClientSend -> capture_fields_after_export -> ClientSave; CGameObject::net_Save вызывает CScriptBinder::save; inventory/eatable net_SaveRelevant возвращает TRUE. Затем before_save сериализует Lua-таблицы. Поэтому binder save — подходящая точка обновить данный кэш без ожидания следующего update. Она не гарантирует отсутствие изменений в более поздних save_state callbacks.

## Проверки

После правки 25 checks PASS: свежие uses/condition roundtrip, отсутствие gameplay setters при save, mirror не применяет и не затирает таблицы, pending restore до первого update, zero uses, unregister cleanup, повторный save, legacy без coop API, динамический/latched mirror, USE_MARSHAL=false и обычный предмет. Прогон повторён на установленном Game script. Native/exe не менялись, повтор полной C++ регрессии не требовался.

Логи .graphify-build/b12-item-roundtrip-before.txt, b12-item-roundtrip-after.txt, b12-item-roundtrip-installed.txt. Бэкап всех четырёх исходных скриптов: Backups/2026-11-19-214647-before-item-save-refresh. Канонический скрипт Docs/runtime/b11/bind_item.script и Game/Game copy/Game copy 2 совпадают: SHA256 96B7CAB63B05CE69DA0A00DAE9B4441171794D4C5F2A8B3827E861EDB778EFF7. Manifest .graphify-build/b12-item-save-installed.json.

## Предел и следующий шаг

На common mirror первый update намеренно не восстанавливает ни uses, ни condition: тест подтверждает gate, а не синхронизацию. Поэтому импорт CSB2 должен происходить в явно определённой точке после загрузочных callbacks и не полагаться на обычный item update. Исправление закрывает конкретный stale-cache сценарий host/solo; не доказывает согласованность всех Lua/native данных, не исправляет неизвестные архивные варианты и не включает общий мир.

После игровой проверки продолжить roundtrip выбранных полей dog/medkit через native load и определить точку применения CSB2; параллельно подготовить единый комплект checkpoint+четыре payload без включения импорта до выполнения его критериев. B1.2.2 остаётся открытым.

## Проверка 19 ноября, 22:32 — частичная приёмка

Пользователь сообщил, что сохранение предметов и действия прошли, но join выполнен с загруженного уровня; на клиенте работал AI, погода отличалась. Логи Game (22:32:28, 981215 bytes) и Game copy (22:32:29, 414681 bytes) подтверждают bootstrap=0, один welcome и leave; захвата/передачи bootstrap-снимка и строк bindings/materialization нет. Capture objects/checks/reads нулевые, поэтому они не доказывают успешный снимок этой попытки. FATAL ERROR/SCRIPT ERROR/stack trace по проверке не найдены.

coop_join в coop_session.cpp допускает живого actor при g_pGameLevel, выставляет g_menu_client=false и использует прежний диагностический вход. Он намеренно сохранялся в b0-contract.md для ранней регрессии, но не является конечным сценарием клиента. Загруженный собственный мир не превращается в host mirror, что объясняет самостоятельный AI. Погода пока не синхронизируется. Этот прогон не принимается за проверку B0/B1 bootstrap.

Одиночный save/load числа использований/состояния подтверждён пользователем; сетевая приёмка скрипта через join из меню пока ожидается. Повторять одиночную часть не требуется. Перед конечной реализацией вход с уровня должен либо явно отказываться с указанием вернуться в меню, либо проходить полноценную выгрузку/host-bootstrap; молчаливый переход в старый режим недопустим. Изменение этого маршрута в данном приёмочном ходе не выполнялось.

## Итоговая приёмка 19 ноября, 22:37

Пользователь подтвердил повторный прогон из меню. Логи Game (22:37:35, 418281 bytes), Game copy (22:37:36, 559455 bytes): два принятых снимка unchanged=1/baseline_valid=1/accepted=1; оба CSB2 medkits=3/dogs=0, 307 bytes. Два welcome, два materialization applied=1 (online=planned 1524 и 1525), две выгрузки клиента. Bindings records=observed=26523/complete=1/common=live=1549/unavailable=0, unresolved=0/failed=0. Mirror final enforcement=offline_only, scheduled=0/think=0/visibility=0/memory=0, scheduled_blocked=17.

Host status: writes attempts=0, callbacks failures=0, fields objects=4/checks=1165/reads=4660/failed=0; journal failed=0/save_rejected=0. Отдельных status-счётчиков второго capture нет, его принятие подтверждено boundary. Ошибок FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/connect failed в проверенных логах не найдено. В сочетании с ранее подтверждённым одиночным save/load подшаг принят, B074 fixed. B1.2.2 остаётся открытым.

Уточнение диагностики: bootstrap в status — это текущая фаза PH_WAIT_WORLD, а не запомненный способ входа. После успешного входа из меню значение тоже 0. Предыдущий диагностический вход установлен по сообщению пользователя и отсутствию capture/materialization/bindings, а не по одному bootstrap=0. Для будущей приёмки проверять весь путь и bindings; прежняя формулировка о самом флаге была недостаточно точной. B075 о сохранённом join с уровня остаётся open.