# B1.2.2 — контроль полей между save-callbacks

18 ноября 2026. Добавлена обязательная проверка выбранных runtime-полей до save и после успешных callbacks. Protocol=10/common_world=0, atomic=0; игровая приёмка пройдена.

## Что проверяется

В prepare_objects_for_save после ClientSend и до ClientSave собирается фиксированный список online runtime dog_weak/medkit и их канонические 89-byte состояния CSB2. Сохраняются жизнь, локальный id, точный runtime pointer для сравнения, родитель, вершины, поза root, здоровье/condition/uses и death-поля. Включены также личные выбранные предметы: при проверке согласованности сохраняемого мира нельзя игнорировать их лишь потому, что они исключены из common replication. Это не расширяет право их импорта.

После каждого успешно вернувшегося binder save и net_SaveRelevant (включая законный FALSE), после общего before_save/after_save и после возврата ALife.save сверяются исходный Scope/sequence/registry/level/frame, отсутствие failed/pending и состояние каждого отслеживаемого объекта. Runtime разрешается заново и приводится к CGameObject перед сравнением указателя; старый указатель не разыменовывается. Reader повторно проверяет жизнь, online, секцию, родителя и тип. Все байты сравниваются точно, без epsilon.

Любое обнаруженное расхождение выставляет capture_failed и capture_field_failed, пишет фазу и жизнь (0 при изменении общей boundary), увеличивает save_rejected и запрещает Pair. Последующее восстановление прежнего значения не снимает отказ. Callback всё же уже выполнил свои действия: это отказ снимка, не rollback мира. Начальная невозможность прочитать выбранный объект помечает попытку невалидной; частичные файлы не публикуются. ClientSend уже обновил серверные graph/node, поэтому обычное обновление серверных полей до binder-save не даёт ложного расхождения. Вложенный prepare не может заменить эталон и приводит к отказу.

Проверка неактивна вне co-op snapshot. Кэш очищается после capture, смены Scope и cleanup; счётчики последней попытки сохраняются для status. Новая попытка переснимает исходные значения. Исключения сохраняют обработку предыдущего подшага. Список ограничен размером runtime-реестра (не более 65535); сравнение проходит только по выбранным объектам, а не сканирует весь мир на каждом callback.

Status: coop capture fields objects/checks/reads/failed/atomic=0. По reads можно оценить стоимость: число выбранных объектов × число выполненных проверок; для плотных сцен эту стоимость нужно учитывать перед расширением классов.

## Пределы

Проверка ловит прямые изменения выбранных полей, даже если соответствующий journal hook не сработал, а также A→B→A между двумя проверками. Она **не обнаруживает неперехваченное A→B→A целиком внутри одного callback**. Обычные уже подключённые hooks обнаруживают такие изменения через sequence, но покрытие ещё не полное. Тест явно сохраняет этот предел, atomic=1 не выставляется.

Новые выбранные жизни/Ready и retirement контролируются прежними journal/boundary hooks; сам список не перестраивается во время save. Поля неподдержанных объектов, содержимое Lua-таблиц и их промежуточная сериализация не объявлены проверенными. Для следующего подшага нужно проследить изменяющие API, доступные успешным save-callbacks, и добавить наблюдение записи в покрываемые поля во время захвата: одним сравнением на выходе доказать отсутствие ABA нельзя. Затем сверить сериализацию native/scoc с этой границей.

## Проверки

Docs/test-b12.ps1: **824 PASS** (193 journal +147 checkpoint +200 native capture +248 baseline +20 boundary +16 callback faults), плюс два сценария бюджета. Actual begin/check функции извлечены из coop_world.cpp. Проверены отсутствие изменений, незажурналированная поза/health/death/vertex, sticky отказ, новая жизнь/runtime, выгрузка уровня, смена frame, pending Ready, изменение sequence, личная condition/uses, parent, удаление, неактивность, пустой список и начальная отсутствующая жизнь. Отдельный сценарий показывает предел ABA внутри одной проверки. Native binder-тесты подтверждают вызов проверки только после успешного callback. Source-order проверки контролируют этапы before_save/after_save/save_return.

B1.1 PASS: .graphify-build/b12-callback-fields-b11-tests.txt. Бэкап: Backups/2026-11-18-133232-before-callback-fields. Сборка: .graphify-build/b12-callback-fields-build.txt. Lua не менялась.

## Приёмка

Чистый Кордон/host рядом с dog_weak, Game copy входит из меню. Проверить набор/InMap, status обеих сторон, повторный вход и leave хоста; вне сессии чистый save/load. Ожидается host capture fields objects>0/checks>0/failed=0, boundary accepted=1. При отказе достаточно первого сообщения и лога; оставшиеся проверки не нужны. Существенную задержку входа также сообщить — стоимость нового чтения видна в counters.

Полная финальная сборка exit=0. Установлено во все три копии: SHA256 78443B12A42FE13A545F7D9B301C6C092DBA3F2AEFDA8799602110871C80E5AA, bytes=26836992. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-18-194814-before-callback-fields-install. Manifest: .graphify-build/b12-callback-fields-installed.json. Игровая приёмка пройдена; результаты ниже.


## Приёмка 18 ноября, 19:56

Пользователь подтвердил весь прогон без сообщения о задержке. Логи Game (19:56:15, 417562 bytes) и Game copy (19:56:16, 555551 bytes): host capture fields objects=6/checks=1170/reads=7020/failed=0; callback failures=0; journal active=1/sequence=575/failed=0/save_rejected=0. Оба capture boundary unchanged=1/baseline_valid=1/accepted=1/atomic=0. Оба baseline CSB2: dogs=2/medkits=4/dead_dogs=1, 574 bytes. Счётчики не являются измерением времени выполнения.

Оба входа: materialization online=planned=1502 и 1507/applied=1. Client status bindings records=observed=26527/complete=1/common=live=1532/unavailable=0, materialization unresolved=0/failed=0. Клиентские capture counters нулевые, journal inactive — ожидаемо. Две выгрузки mirror audit. Поиск FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/! coop — без совпадений. Одиночный save/load подтверждён пользователем. Подшаг принят; внутри-callback ABA и общая атомарность ещё не закрыты.
