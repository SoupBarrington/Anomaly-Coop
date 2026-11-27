# B1.2.2 — начальное здоровье внутри совпадающего состояния жизни

20 ноября 2026. Добавлено восстановление health выбранной dog_weak в runtime и серверном объекте. Protocol=11, common_world=0, atomic=0, full_applied=0. Игровая приёмка подтверждена пользователем и логами 20 ноября, 01:34.

## Поддерживаемые состояния

Первоначальный scalar preflight больше не требует числового равенства здоровья. Для живой собаки ожидаемый и загруженный health должны быть положительными, обе отметки dead — нулевыми. Для мёртвой обе отметки dead должны быть единицей, health — неположительным (инвариант SelectedState::valid). Незавершённая смерть (health<=0/dead=0), переход жив→мёртв или мёртв→жив отклоняются до любых scalar-записей.

Это выбранная в контракте политика первого importer: неподдержанные переходы отказывают явно, а не реализуются через обычные Hit/KillEntity/Die с игровыми последствиями. Путь изменения смерти до net_Spawn в этом шаге не включён. Существующие тела сохраняют свой тип и локальную отметку смерти.

В проходе подготовки всех targets дополнительно проверяется серверный killer invariant: при ожидаемом health>0 get_killer_id должен быть 65535. CSE set_health содержит VERIFY этого условия; guard предотвращает assertion до первой записи в наборе.

Запись: runtime CEntity::SetfHealth → CEntityCondition::SetHealth; server get_health/set_health. Runtime setter — присваивание здоровья с существующим уведомлением coop журнала, не Hit или Die. На mirror авторитетный journal_registry отсутствует; нет глобального отключения защит и вызова Lua. Затем штатное повторное чтение всех scalar-полей проверяет точное здоровье. Корневые позы применяются только после успешного scalar readback.

В строке initial_scalars добавлено health_restored — число собак, у которых runtime или server здоровье отличалось перед записью. Ноль допустим: обычный native load часто уже переносит правильное значение. Клиент не начинает повторять текущий урон хоста; это здоровье на checkpoint, не онлайн-поток событий.

## Проверки

Полный B1.2: 1679 checks PASS + два сценария бюджета и порядок scalar→pose→WorldLoaded. Добавлены 6 preflight checks; извлечённый scalar importer теперь проверяет положительное отличающееся здоровье, dead→dead здоровье, setter readback failure, отказ transient/lifecycle mismatch и killer invariant до ранней записи аптечки. Native fixture использует модели runtime/server setter; полная сборка проверяет настоящую доступность API. Число checks включает проверки server setter invariant в модели.

B0: 89 групп PASS, включая fail-closed scalar/pose bootstrap. B1.1 PASS. Логи `.graphify-build/initial-health-{tests,b0,b11,build}.txt`.
Source backup: `Backups/2026-11-20-012334-before-initial-health`.

## Приёмка и продолжение

Чистый Кордон/host с живой (желательно раненой, но не погибшей) и мёртвой dog_weak; клиент входит из меню. Нужны набор/InMap, initial_scalars/initial_poses verified=1, leave/rejoin, leave хоста; без сессии обычный бой/лечение и чистый save/load. Специально вызывать расхождение или промежуточную смерть скриптом не нужно: отказы проверены стендом.

После приёмки граница начального восстановления selected-полей имеет явную политику поддержанных состояний. Далее сверка согласованности checkpoint и удержание/догонка хвоста журнала по плану B1.2. B1.2.2 не закрыт: local death age/полный ragdoll/все callbacks не объявлены синхронизированными или атомарными.


## Установка

Полная сборка exit=0, установлено 20 ноября 01:26 в три копии. SHA256 exe: `677F3AFBE949489921F4A805040B75EF2EF8D92106BE266C731B91AB12CB27E1`.
Manifest `.graphify-build/b12-initial-health-installed.json`, backup `Backups/2026-11-20-012643-before-initial-health-install`. Приёмка ожидается.


## Приёмка 20 ноября, 01:34

Пользователь подтвердил весь прогон. Логи host/client: 417756/559992 bytes, LastWriteTime 01:34:05/01:34:06; копии и SHA256 в `.graphify-build/b12-initial-health-acceptance/`.

Оба checkpoint: snapshot=1/base=208 и snapshot=2/base=745, boundary accepted=1/unchanged=1, CSB2 574 bytes, dogs=2/medkits=4/dead_dogs=1; получатель verified=1. В обоих входах initial_scalars preflight=1/verified=1/rows=6/items=4/dead=1/health_restored=0. В load_compare живая dog_weak life=27268 имеет health=0.248191/0.248191, мёртвая life=27267 — -1/-1. Таким образом раненая собака присутствовала; нулевой health_restored означает, что native load уже восстановил значение. Ветка исправления различающегося health подтверждена стендом, не этим игровым прогоном.

Оба initial_poses verified=1/roots=3/characters=1/shells=2. Bindings complete=1: observed=expected 26251 и 26159. Materialization online=planned 1507 и 1508, applied=1. Два welcome и две выгрузки mirror подтверждены. initial restore failed/rejected, FATAL/SCRIPT ERROR/stack trace/Lua error/connect failed не обнаружены. Одиночный бой/лечение/save-load подтверждены пользователем.

Подшаг принят. Следующий по плану — сверка согласованности выбранного checkpoint и удержание хвоста журнала на время bootstrap. Не требуется повторять тесты здоровья без новых изменений. B1.2.2 остаётся открыт; unsupported переходы dead по-прежнему отклоняются, полный ragdoll и непрерывные события ещё не включены.
