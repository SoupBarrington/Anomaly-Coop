# B1.2.2 — начальные корневые позы и физика

20 ноября 2026. Реализовано начальное применение root pose выбранных dog_weak/medkit; игровая приёмка подтверждена пользователем и логами 01:17. Protocol=11, common_world=0, atomic=0, full_applied=0. Это одноразовая установка checkpoint, не поток движения.

## Применение

После scalar restore, до WORLD_LOADED вновь проверяется весь selected-набор и совпадение scalar-полей. Для каждого root проверяются Scope/life, mirror, runtime/server, конечная жёсткая матрица (ортонормальность/детерминант +1, допуск .002), позиция внутри ph_boundaries. Attached предметы сохраняют положение относительно владельца, самостоятельная pose им не назначается.

Живая собака требует существующего character controller и отсутствия shell: CPHMovementControl::SetPosition переносит контроллер, скорость обнуляется, затем обновляются XFORM и server o_Position/o_Angle. ForceTransform не используется, потому что в движке он выполняет CollisionCorrectObjPos и игнорирует мёртвых.

Мёртвая собака и корневая medkit требуют активной непустой shell. До записи проверяется текущая матрица shell; применяется существующий SetGlTransformDynamic. Этот API вычисляет относительное перемещение и переносит элементы shell с очисткой истории движения. Затем обновляются XFORM и server position/angle. Enable/AI/Die/loot не вызываются. Скорости shell сохраняются из native загрузки, корневое применение не замораживает последующее физическое движение.

Все targets подготавливаются до первого перемещения. После записи проверяется XFORM и физическая позиция: movement GetPosition либо shell GetGlobalTransformDynamic. Допуски сравнения: .002 единицы координат, .0002 компоненты базиса. При отказе reason пишется в лог, клиент не отправляет WORLD_LOADED, загружаемый мир выгружается. После ошибки повторной проверки отдельного rollback нет; как и scalar restore, это fail-closed bootstrap, не атомарная игровая транзакция.

Строка успеха: `coop initial_poses verified=1 roots=... characters=... shells=... root_applied=1 full_applied=0 ragdoll=native`.

## Ограничения

Поза отдельных костей тела остаётся из native snapshot, CSB2 её не содержит; это не восстановление полного ragdoll хоста. Анимации/внутренние NET и AI-кэши не становятся авторитетным сетевым потоком. Последующее движение, хвост журнала, несовпадающие health/dead и точный возраст тела ещё требуют реализации. Неподготовленная/отсутствующая shell отклоняется явно; простое присваивание матрицы вместо физики не допускается.

## Проверки

B1.2: 1654 checks PASS, два сценария бюджета, порядок scalar→pose→WORLD_LOADED. Новые 12 проверок rigid/tolerance и 32 проверки извлечённых production reader/matrix/apply. Проверены поздний отсутствующий controller без раннего перемещения предмета, неактивная/пустая/отсутствующая shell, неверная матрица, bounds, binding, mirror, повторное применение, отказ физического readback, труп через shell, attached item без shell.

Fixture заменяет физические API управляемыми моделями; это проверка ветвления и вызовов, а не доказательство работы ODE/ragdoll в настоящем движке. Нужна игровая проверка. B0: 89 групп PASS, включая отказ pose restore до WorldLoaded. B1.1 PASS.

Source backup: `Backups/2026-11-20-010920-before-initial-poses`. Логи `.graphify-build/initial-poses-{tests,b0,b11,build}.txt`.

## Игровая проверка

На чистом Кордоне/host рядом должны быть живая и убитая dog_weak и созданная общая medkit на земле. Клиент входит из меню: InMap/набор, положение и отсутствие резкого разлёта тел/предметов, status, leave/rejoin, leave хоста. Без сессии — бой, подбор/выброс, чистый save/load. При отказе входа нужен первый сбой и лог; дальнейшую регрессию не повторять. Движения собаки хоста клиент пока повторять не должен.


## Установка

Полная сборка exit=0. Установлено 20 ноября, 01:13 в Game, Game copy, Game copy 2. SHA256: `F335CFD9814BDD6F2E05A559CFBC365BC61AFF6FEB2D7E360C1742CC2D395AC9`.
Manifest `.graphify-build/b12-initial-poses-installed.json`, backup `Backups/2026-11-20-011310-before-initial-poses-install`. Игровая приёмка ожидается.


## Приёмка 20 ноября, 01:17

Пользователь подтвердил весь прогон. Логи host/client: 426052/1103010 bytes, LastWriteTime 01:17:49/01:17:50; копии и SHA256 в `.graphify-build/b12-initial-poses-acceptance/`.

Четыре успешных bootstrap с checkpoint snapshot/base 1/0, 2/316, 3/731, 4/1263. Все host boundary accepted=1/unchanged=1, все полученные bundle verified=1. Первый снимок содержал только три attached medkit: roots=0, поэтому он отдельно не подтверждает физическое перемещение. Второй: две dog_weak, одна мёртвая; roots=2/characters=1/shells=1. Третий и четвёртый: две dog_weak и четыре medkit, dead_dogs=1; roots=3/characters=1/shells=2, initial_poses verified=1/root_applied=1/full_applied=0. Эти два входа покрывают живой controller, shell трупа и корневой аптечки.

Во всех входах scalar preflight/verified=1; bindings complete=1, observed=expected (26332,26325,26281,26205). Materialization online=planned (1511,1514,1512,1513), applied=1. Подтверждены четыре welcome и четыре выгрузки mirror. initial_poses rejected/restore failed/FATAL/SCRIPT ERROR/stack trace/Lua error/connect failed не обнаружены. Отсутствие разлёта/провала, обычный бой, подбор/выброс и одиночный save/load подтверждены пользователем.

Подшаг принят. Это начальные root-позы; полное состояние ragdoll, непрерывное движение и хвост изменений во время bootstrap ещё не синхронизируются. Следующий пункт по контракту — закрыть поддерживаемость начального selected-состояния при несовпадающем health/dead и проверить согласованность checkpoint перед удержанием/догонкой журнала. B1.2.2 остаётся открыт.
