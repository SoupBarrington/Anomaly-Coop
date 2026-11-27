# B1.2.2 — сравнение CSB2 с загруженным runtime

19 ноября 2026. Диагностическая сборка установлена; игровая приёмка подтверждена пользователем и логами 23:10. Protocol=11, common_world=0, atomic=0, applied=0. Импорт состояния и движение общего мира этим изменением не включаются.

## Реализация

После coop_world_ready и успешного coop_world_bindings_ready, до WORLD_LOADED и выдачи личного набора, клиент один раз сравнивает полученный CSB2 с загруженным миром. Reader переводит host life через coop_world_resolve; локальный life не приравнивается к host life. Проверяются online, секция server/runtime, родитель через отдельную привязку, доступность объекта. Недоступные объекты учитываются как unresolved, а не подменяются.

Читаются graph/node, мировая матрица корневого объекта, здоровье/завершённая смерть/два времени смерти dog_weak, uses/max_uses/condition medkit. Сравнение точное и диагностическое: даже малые float-расхождения учитываются, это не допуски будущего импорта. Local death clock закономерно может отличаться после загрузки. Невалидные числовые поля отмечаются отдельно. Первые четыре отличающиеся строки и агрегаты пишутся в лог; состояние не меняется, вход не отклоняется. Проверка не доказывает атомарность снимка, сохранность хвоста журнала или корректность всех native/Lua-полей.

## Проверки

B1.2: 1537 checks PASS, два сценария pose budget, проверка порядка вызова после bindings/до WORLD_LOADED. Добавлены 12 проверок маски различий и 12 проверок извлечённого production reader (remap host life, parent, отсутствующая привязка, offline/destroyed/wrong section, аптечка). Resolver в этом fixture заменён таблицей, это не повторная проверка его внутренней реализации.
B0: 87 групп PASS, включая реальный session/Winsock. B1.1 PASS. Полная сборка exit=0.

SHA256 exe: `6E1A095E6B6FEB97D2DDF642FBECF8C2EC38440251B5B19BE74FE61FA4E64306`.
Установлен 19 ноября 23:05 в Game, Game copy, Game copy 2. Manifest: `.graphify-build/b12-load-compare-installed.json`.
Source backup: `Backups/2026-11-19-230127-before-load-compare`; exe backup: `Backups/2026-11-19-230517-before-load-compare-install`.

## Игровая приёмка

Нужен вход именно из меню, с dog_weak рядом с хостом и общей medkit на земле до входа клиента. Желательно одна живая и одна убитая dog_weak. Проверить InMap/набор, status, leave/rejoin и leave хоста, одиночный save/load. Логи load_compare нужны для решения о начальном применении; ненулевой different сам по себе не означает поломку. B1.2.2 остаётся открыт.


## Результат приёмки 19 ноября, 23:10

Пользователь подтвердил весь прогон, без пропусков. Логи host/client: 417663/545810 bytes, LastWriteTime 23:10:06; копии и SHA256 сохранены в `.graphify-build/b12-load-compare-acceptance/`.

Оба bootstrap: host snapshot=1/base=290 и snapshot=2/base=969; CSB2 485 bytes, dogs=2, medkits=3, dead_dogs=1; boundary accepted=1/unchanged=1. Клиент verified=1 для соответствующих checkpoint, read=5/rows=5/unresolved=0. В обоих сравнениях different=2/mask=100: pose=2, local_clock=1, game_clock=1; identity/navigation/health/death/uses/condition/invalid=0. Мёртвая dog_weak life=27460 имеет mask=100, живая life=27461 mask=4. Три аптечки совпали по всем наблюдаемым полям; это не доказывает восстановление изменённых uses/condition во всех сценариях.

Materialization online=planned=1487/applied=1; bindings complete=1 (26466/26466, затем 26396/26396). Два welcome и две выгрузки mirror подтверждены. FATAL/SCRIPT ERROR/stack trace/Lua error/assertion/connect failed не найдены. Одиночный save/load подтверждён пользователем.

Следующий подшаг: разобрать восстановление позы и времён смерти и определить безопасное начальное применение selected CSB2. По Entity.cpp локальный death clock устанавливается заново при net_Spawn, а game clock берётся из серверного объекта; причину расхождения game_clock ещё необходимо проследить, не объявлять ожидаемой без проверки. Диагностика пока не печатает величины смещения поз/clock, поэтому степень различий не установлена. Полное восстановление runtime и B1.2.2 не завершены.

Уточнение следующего подшага: проверка порядка вызова в test-b12.ps1 ранее находилась после exit и не выполнялась; перенесена и фактически пройдена в [native roundtrip](b12-native-roundtrip-report.md). Числовые native checks предыдущего отчёта корректны.
