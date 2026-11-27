# B1.2.2 — первоначальное восстановление выбранных скалярных полей

19 ноября, 23:35. Сборка установлена в Game, Game copy, Game copy 2; игровая приёмка подтверждена 20 ноября логами и пользователем. Protocol=11, common_world=0, atomic=0; полное applied=0 остаётся корректным: позы и хвост журнала ещё не применяются.

## Поведение

После loaded bindings, диагностического сравнения и до WORLD_LOADED вызывается coop_world_apply_loaded_scalars. Сначала декодируется CSB2 и проверяется весь набор: checkpoint/Scope, строго возрастающие host lives, доступность и валидность runtime, секция/родитель/graph/node, совпадение здоровья и признака завершённой смерти. Для medkit требуется одинаковый max_uses, uses<=max_uses и condition в [0,1]. Затем отдельно разрешаются все указатели runtime/server и проверяется mirror domain; до окончания этих двух проходов записей нет.

Восстанавливаются:
- medkit: runtime remaining uses и condition, server condition;
- уже мёртвая dog_weak: runtime и server game_death из CSB2.

Здоровье, переход жив/мёртв, pose и локальный death clock не изменяются. Несовпадение здоровья/признака смерти пока означает отказ всего bootstrap. Позы могут отличаться; они явно отложены. Max uses — конфигурационное ограничение, не переписывается.

Для аптечек используется friend writer, определённый только в coop_world.cpp. Нет общего отключения mirror guards, Lua-export setter, вызова consume/Die, лута или записи в авторитетный журнал. После записи повторно читаются все строки: должны совпасть все наблюдаемые поля, кроме pose и локального death clock. Только затем появляется строка `coop initial_scalars preflight=1 verified=1 ... scalar_applied=1 full_applied=0`.

При любой ошибке session вызывает on_peer_lost до WORLD_LOADED. При ошибке проверки после записи отдельного rollback нет: частично изменённый загружаемый клиентский мир выгружается, не допускается к InMap. Это не атомарная транзакция игрового мира и не завершение B1.2.2.

## Проверки

1610 checks B1.2 PASS + два сценария pose budget, проверка порядка before WORLD_LOADED. Из них новые 22 проверки preflight и 28 проверок извлечённых production reader/writer/apply. Покрыты чужой Scope, отсутствующая поздняя привязка, несовпадение здоровья/смерти/max uses, диапазоны condition/uses, не-mirror, поздний неверный серверный тип без ранних записей, идемпотентность, испорченный пакет, отказ повторного чтения после записи, живая собака, сохранность pose/local clock. Fixture заменяет registry/resolver/объекты/часы; actual binary дополнительно успешно собран.

B0: 88 строк PASS, включая отказ initial scalar restore до WorldLoaded и очистку мира; прежняя итоговая строка была статической `DONE 87`, исправлена на 88. B1.1 PASS. Полная сборка exit=0. Логи `.graphify-build/initial-scalars-{tests,b0,b11,build}.txt`.

SHA256 exe: `7EB467C1837348E6567C1D9FC6E76AB9A20419D2DB5B8085F2AE40764BCD2477`.
Source backup: `Backups/2026-11-19-233145-before-initial-scalars`.
Install backup: `Backups/2026-11-19-233549-before-initial-scalars-install`.
Manifest: `.graphify-build/b12-initial-scalars-installed.json`.

## Приёмка и следующий шаг

Чистый Кордон/host, рядом живая и убитая dog_weak, общая medkit; клиент входит из главного меню. Нужны InMap/набор, initial_scalars verified=1 и ненулевой dead/items, затем leave/rejoin, leave хоста; без сессии лечение и чистый save/load. Старый load_compare намеренно печатается ДО восстановления и может по-прежнему показывать game_clock=1.

После приёмки — начальные позы с согласованием физики живого монстра/тела и уточнение начального состояния при отличающемся health/dead. Анимации и поток движения не включены этим шагом.


## Приёмка 20 ноября, 01:05

Пользователь подтвердил весь прогон без пропусков. Логи host/client 418492/555289 bytes (LastWriteTime 01:05:35/01:05:36); сохранены вместе с SHA256 в `.graphify-build/b12-initial-scalars-acceptance/`.

Оба host checkpoint приняты: snapshot=1/base=114 и snapshot=2/base=771, boundary accepted=1/unchanged=1, CSB2 485 bytes, dogs=2/medkits=3/dead_dogs=1. Получатель подтвердил соответствующие snapshot/base, verified=1. В обоих входах initial_scalars preflight=1/verified=1/rows=5/items=3/dead=1/scalar_applied=1/full_applied=0. Исходное load_compare до записи показывает pose=2/local_clock=1/game_clock=1, health/death/uses/condition=0; повторная проверка scalar-полей после записи прошла.

Bindings complete=1: observed=expected 26331 и 26289. Materialization online=planned 1497 и 1485, applied=1. Два welcome и две выгрузки mirror подтверждены. Host status: journal failed=0/save_rejected=0, callbacks failures=0, writes attempts=0, fields objects=6/checks=1154/reads=6924/failed=0.

В начале клиентского лога connect failed 10061; после него оба bootstrap завершились успешно. Ошибок initial scalar restore, FATAL/SCRIPT ERROR/stack trace/Lua error не обнаружено. Лечение и одиночный save/load подтверждены пользователем. Аптечки в этом прогоне и до применения совпадали; восстановление изменённых uses/condition подтверждено native-стендом, а не отдельным изменением этих полей в игре.

Подшаг принят. Следующий шаг — начальное восстановление поз с согласованием физики; полное применение снимка и B1.2.2 ещё не завершены.
