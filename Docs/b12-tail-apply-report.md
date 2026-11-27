# B1.2 — применение первого хвоста и applied ACK

20 ноября 2026. Protocol=13. Игровая приёмка подтверждена пользователем и логами 02:44.

## Граница подшага

CJR1 после загрузки теперь проходит selected replay planner, проверку runtime-целей и применение. Поддержаны State для уже известных dog_weak/medkit без смены жизни: root pose, health, uses, condition и часы уже мёртвой собаки. Неподдержанный kind/life, смена родителя, новая смерть/создание/удаление отклоняют вход; записи не пропускаются ради ACK.

Это один фиксированный диапазон от исходного base до head. Записи после head пока не передаются. Непрерывная синхронизация, полная анимация, ragdoll, навигационные изменения, lifecycle и common_world ещё не включены. B1.2.2 остаётся открытым; atomic=0/full_applied=0. InMap остаётся диагностическим допуском, не обещанием полностью догнанного мира.

## Карта зависимостей и реализация

`coop_session.cpp` → `coop_world_apply_tail` → `coop_selected_replay.h` → существующие scalar/pose writers в `coop_world.cpp`. После проверки CSB2/checkpoint и всего диапазона создаётся внутренний target с исходным checkpoint. Он не объявляется новым снимком.

Scalar и physics preflight выполняются до первой записи. Добавлен явный режим preflight_only к существующим функциям; обычные начальные вызовы сохраняют прежнюю семантику. В physics preflight допускается ещё не восстановленное значение scalar, но проверяются identity/navigation/lifecycle, binding/mirror, матрица/границы, character/shell. Затем скаляры записываются/считываются, позы записываются и проверяются по runtime и физическому телу. Нет Hit/Die/Lua callbacks, снятия guards или повторного создания объектов. Локальные часы смерти сохраняются. При ошибке после записи вызывающий session выгружает bootstrap-мир; rollback не заявлен.

Клиент отправляет новый MSG_TAIL_APPLIED=29 (checkpoint32 + head8) только после успешного применения. Старый MSG_TAIL_RECEIVED=28 больше не принимается. Protocol12 несовместим и отклоняется до bootstrap. На хосте после постановки TAIL_END отмечаются contiguous sent, точный applied ACK двигает курсор; только затем WORLD_CONFIRMED/выдача персонажа. Нельзя подтвердить head выше отправленного или чужой checkpoint. При неуспехе sent/ACK соединение закрывается. Курсор по-прежнему освобождается после допуска игрока; дальнейший suffix — следующий подшаг, не синхронизированный поток.

В логе клиента: `coop tail applied ... verified=1 applied=1 continuous=0`, затем receipt отправлен. На хосте: `coop tail ACK verified ... applied=1 continuous=0`. Release печатает applied_head отдельно от текущего journal head, чтобы не скрывать непереданный суффикс.

## Проверки

Native B1.2: 3910 checks PASS плюс два сценария pose budget и проверка порядка вызовов. Combined fixture использует извлечённые настоящие reader/scalar/pose/apply функции с mock physics: успешные health/uses/pose, неготовый character, killer invariant, wrong checkpoint/scope/life/kind, inactive mirror, отсутствие ранней записи, ошибки readback, пустой хвост. Это не тест настоящего ODE.

Курсор: sent без существующей записи, ACK до sent/не того head, duplicate ACK, пустой диапазон, сохранность после вытеснения подтверждённого события и отказ при потере неподтверждённого суффикса. Планировщик и wire regression остаются в полном наборе.

Session B0: 98 групп PASS; включает новые случаи отказа runtime apply без ACK, запрета старой receipt, отказа cursor ACK и sent. Реальная session компилируется со shim world; native world применяется отдельно в B1.2. B1.1 regression PASS. Результаты: `.graphify-build/tail-apply-b12.txt`, `tail-apply-b0.txt`, `tail-apply-b11.txt`.

Исходники сохранены в `Backups/2026-11-20-021334-before-tail-apply`. Полная сборка exit=0 (`.graphify-build/tail-apply-build.txt`); установлена в три копии в 02:19. SHA256 `A1551CC86B65CAAA4EB5A88649E2CB021773B971F8FB88F0EF1F06789B06C554`. Manifest: `.graphify-build/b12-tail-apply-installed.json`, exe backup: `Backups/2026-11-20-021926-before-tail-apply-install`. Игровой прогон принят; доказательства ниже.

## Приёмка

Чистый Кордон/host, живая dog_weak рядом (создать до входа клиента; во время загрузки не убивать и не создавать новые selected-объекты). Game copy из главного меню: старт/набор/InMap, отсутствие провала/разлёта, status обеих сторон. Повторный вход, leave хоста; без сессии save/load. Сравнить snapshot/base/head и applied ACK в логах. Поза собаки обновляется до фиксированного head; движение после этого пока не передаётся. При отказе остановить проверку и исследовать причину, не менять guard на безусловный успех.

Следующее: непрерывная догонка за фиксированным head с сохранением исходного checkpoint и явной границей каждого диапазона, затем lifecycle/parent и вертикальная приёмка B1.2.

## Результат игровой приёмки, 20 ноября 02:44

Пользователь подтвердил весь запрошенный сценарий. Логи сохранены в `.graphify-build/b12-tail-apply-acceptance/host.log` (999006 bytes) и `client.log` (559679 bytes), SHA256 в manifest.json. Программно сверены два соответствующих capture/apply/ACK:

- Snapshot 1: base128 → head266, 138 записей, 9984 bytes; client changed=1/verified=1/applied=1; host ACK266. Release journal head267, applied_head266, retained=1.
- Snapshot 2: base792 → head865, 73 записи, 5304 bytes; client changed=1/verified=1/applied=1; host ACK865. Release journal head866, applied_head865, retained=1.

В обоих снимках dog_weak=1, medkits=4, dead_dogs=0, CSB2=485 bytes. Initial scalars и повторное применение для хвоста verified=1; позы roots=2/characters=1/shells=1. Это также проверило настоящий физический shell предмета, а не только персонажа собаки. Новую смерть в хвосте этот прогон не проверяет.

Materialization: online=planned1494, затем1495, applied=1. В status первого входа bindings records=observed26375, complete=1, unavailable=0. Два welcome и две mirror-выгрузки, independent AI scheduled=0. Не найдены FATAL/SCRIPT ERROR/stack trace/Lua error, tail lost/rejected, restore failed или unexpected world bootstrap. Одиночный save/load и визуальная корректность — подтверждение пользователя, не вывод из счётчиков.

Подшаг принят. После каждого head осталась одна неподтверждённая запись; она не объявлена применённой. Следующий шаг — дальнейшие диапазоны/догонка и их границы, затем lifecycle. Common_world=0/atomic=0 остаются честными ограничениями.
