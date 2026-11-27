# B1.2.2 — отказ снимка при ошибке save-callback

18 ноября 2026. Исправлена передача ошибки из CScriptBinder::save/net_SaveRelevant в активный co-op capture. Protocol=10/common_world=0; atomic=0, игровая приёмка пройдена.

## Найденный путь неполного save

Обе native-функции binder имеют catch(...), который очищает binder и продолжает работу (save) либо возвращает FALSE (net_SaveRelevant). В первом случае часть packet уже может быть записана; во втором объект может оказаться пропущен в runtime save. Ранее co-op capture не узнавал об этом, и валидная таблица selected fields сама по себе не доказывала полноту Lua/native packet.

Теперь внутри этих двух catch перед прежним clear вызывается coop_world_capture_callback_failed. Только при активном capture_registry он выставляет capture_failed, увеличивает счётчик с насыщением u32 и пишет фазу binder_save/binder_save_relevant. Никаких изменений поведения обычного save вне co-op capture не добавлено; прежние clear/возвраты сохраняются. Законный FALSE или отсутствие binder не считаются ошибкой.

В coop_world_snapshot весь вызов ALife.save(packet) обёрнут try/catch: пойманное исключение отмечается фазой alife_save, затем выполняется прежний путь восстановления глобальных имён save и очистки временных файлов. Capture_failed запрещает encode/read/publish Pair, невалидный Pair очищается. Это отказ попытки, а не rollback уже изменившегося мира. journal_failed не устанавливается от ошибки сериализации; новая попытка сбрасывает capture_failed и callback counter. Save_rejected учитывает callback failure наряду с изменением boundary.

Status: coop capture callbacks failures=N last_attempt=1. Счётчик относится к последней начавшейся попытке снимка, очищается новой попыткой и сменой Scope. Каждый отказ также пишет фазу. Обработчик не является общим перехватчиком всех Lua-ошибок: fatal/assert, ошибки с обычным возвратом nil/false и ошибки, поглощённые самим Lua-кодом, автоматически исключениями не становятся.

## Что установлено о Lua

Проверены текущие loose bind_monster.script и bind_item.script: при USE_MARSHAL monster save пишет базовый marker, а save_state переносит xr_logic поля в таблицу; item binder save пуст, общий item save_state передаёт таблицы uses/condition. В ветке без marshal xr_logic.save_obj может вызвать save активной схемы.

alife_storage_manager.script отсутствует среди loose scripts. Проверен ранее извлечённый экземпляр .graphify-build/b0-scripts/scripts/alife_storage_manager.script: before_save вызывает общий SendScriptCallback(save_state), переносит pstor, очищает пустые таблицы, marshal.encode и пишет scoc; after_save пуст. Это анализ извлечённого исходника, не доказательство идентичности всех потенциальных подключённых пакетов/аддонов. Общий dispatcher вызывает произвольные зарегистрированные функции/методы. Для полной согласованности остаются успешные callbacks, изменяющие мир, и связь native packet с scoc. Atomic=1 не заявлен.

Существующая выдача случайного имени снимка запрещает заранее существующие scop/scoc и резервирует lock через CREATE_NEW. Поэтому отсутствие нового scoc не может молча подмениться старым файлом того же имени; read_file проверяет наличие, ненулевой размер и полное чтение. Это также не гарантирует семантическую корректность содержимого.

## Проверки

Docs/test-b12.ps1: **781 PASS** (193 journal + 147 checkpoint + 159 native capture + 248 baseline + 20 boundary + 14 callback faults), плюс два сценария бюджета. Новые тесты извлекают настоящие CScriptBinder::save/net_SaveRelevant и обработчик capture failure из cpp. Проверены исключение после записи части packet, exception relevant, сохранение прежнего clear/FALSE, отсутствие binder, успешная новая попытка, inactive/solo, фаза alife_save и насыщение счётчика. Полный ALife save и настоящие Lua ошибки не исполняются этим mock-стендом.

B1.1 PASS: .graphify-build/b12-save-callback-b11-tests.txt. Бэкап: Backups/2026-11-18-132400-before-save-callback-failure. Сборка: .graphify-build/b12-save-callback-build.txt. Lua не менялась.

## Приёмка

Чистый Кордон/host → клиент из меню: набор/InMap, status обеих сторон, leave/rejoin и leave хоста. Без сессии — чистый save/load. Ожидаются capture callbacks failures=0, boundary accepted=1. Намеренно повреждать binder или вызывать Lua-error в игре не требуется: отказ пойманного исключения проверен native-стендом.

Полная сборка exit=0. Установлено во все три копии: SHA256 FCD8C7F1666841E2080070AB3C2F3854999A6FFCF60E1EDA0C86BF6C66A7BB5A, bytes=26831872. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-18-132615-before-save-callback-install. Manifest: .graphify-build/b12-save-callback-installed.json. Игровая приёмка пройдена; результаты ниже.


## Приёмка 18 ноября, 13:27

Пользователь подтвердил весь прогон. Логи Game (13:27:58, 415340 bytes) и Game copy (13:27:59, 549919 bytes): оба capture boundary unchanged=1/baseline_valid=1/accepted=1/atomic=0. Host и client capture callbacks failures=0. Host journal active=1/sequence=0/failed=0/save_rejected=0; client journal inactive/failed=0. Оба baseline CSB2 valid=1, dogs=0/medkits=3 (307 bytes).

Оба входа materialization online=planned=1487/applied=1. Client status bindings records=observed=26227/complete=1/common=live=1512/unavailable=0; materialization unresolved=0/failed=0. Две выгрузки mirror audit. Поиск FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/! coop — без совпадений. Одиночный save/load подтверждён пользователем. Fault-путь подтверждён native-стендом, а не намеренным повреждением Lua в игре. Подшаг принят, atomic=0 и B1.2.2 остаются открытыми.
