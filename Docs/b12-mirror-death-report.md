# B1.2 — mirror death и физическое тело dog_weak

20 ноября 2026, 03:21. Protocol=15 установлен в три копии. Смерть и продолжение потока подтверждены логами 03:29; полный сценарий подтверждён пользователем.

## Поведение

Накопленный CJR2 replay теперь использует PlanDogDeath. Завершённая смерть существующей dog_weak создаёт ровно один локальный corpse shell до applied ACK. Следующие диапазоны обновляют уже мёртвое состояние без нового создания тела. Неизвестные жизни, новые объекты, смена parent и прочие неподдержанные события всё ещё отклоняют поток. Полные анимации смерти, костная поза/импульс хоста, синхронный лут и плавность не реализованы.

## Путь применения

coop_world_apply_selected_plan проверяет Scope, уникальность действий смерти, точную жизнь/секцию и согласованность временных отметок с финальными строками. Все still-live цели и остальные scalar/physics targets проверяются до первой записи. Для этой проверки только локальная копия ожидаемых death-строк временно представляет ещё живой объект; накопленный target остаётся неизменным. После создания всех тел выполняются обычные scalar/pose writers и readback. Ошибка после записи — unload без ACK, а не rollback/повтор Die.

CoopMirrorDeathAccess в base_monster.cpp доступен через narrow coop_mirror_dog_death. Проверяет mirror binding, точную секцию dog_weak, живой/зарегистрированный объект, тип etBitting/esAlive, живой character без shell, валидную skeleton visual, отсутствие simplified visual/animation movement. Preflight ничего не меняет.

Применение задаёт локальные часы смерти и host game clock, health, снимает локальное членство seniority/monster_squad и grouping, отключает реакцию на звук. Используется квалифицированный CEntity::set_ready_to_save (без производного AI-пути). Штатные CEntityAlive/CBaseMonster::Die, RELATION_REGISTRY, eDeath, GE_ASSIGN_KILLER, loot и StateMan finalization не вызываются; общего снятия guards нет. Узкие friend-доступы объявлены в CEntity/CBaseMonster/CCharacterPhysicsSupport, не экспортируются в Lua.

Прямой ActivateShell создаёт локальную физику без сохранённого локального hit из in_Die; его существующий CreateShell уничтожает живой character и переводит physics support в esDead. После вызова обязательны AlreadyDie/health, esDead, отсутствие character и активный непустой shell. Конечная root pose и серверные health/game-death поля затем восстанавливаются общим writer. Host local death clock не записывается в runtime клиента. Server killer пока не синхронизируется, никаких новых killer-событий клиент не посылает.

## Проверки

B1.2: 5435 checks PASS + два pose-budget сценария/source ordering. Извлечённый настоящий CoopMirrorDeathAccess/entry проверен 32 checks с mock-физикой: preflight-отказы по роли/секции/состоянию/визуалу/контроллеру, отсутствие ранних изменений, локальные часы, членство, shell, повторный вызов и ошибка создания тела. Native world bridge проверяет весь plan writer, ранний отказ, смерть→readback→накопленный head и повторную tag5 без второго тела. Исходник helper также проверяется на отсутствие eDeath/RELATION_REGISTRY/u_EventSend/::Die.

B0: 102 группы PASS, в том числе live death перед ACK и повтор одинакового события без нового действия смерти. Protocol14 отклоняется до соединения. B1.1 regression PASS. Полная сборка exit=0. Логи `.graphify-build/mirror-death-b12.txt`, `mirror-death-b0.txt`, `mirror-death-b11.txt`, `mirror-death-build.txt`. Моки не доказывают работу ODE/визуального ragdoll; это предмет игровой приёмки.

## Установка

SHA256 `2166D5AD84AD42247517C34931E41C0F9DA195CF9F50359923730CF04CC2687D` одинаков в Game/Game copy/Game copy 2. Manifest `.graphify-build/b12-mirror-death-installed.json`. Source backup `Backups/2026-11-20-031814-before-mirror-death`; exe backup `Backups/2026-11-20-032154-before-mirror-death-install`. Скрипты не менялись.

## Приёмка и оставшаяся граница

Создать dog_weak до подключения, host на чистом Кордоне, клиент из меню. После InMap убить её на хосте: на клиенте должно появиться тело, поток не закрыться; положение трупа не обязано совпадать по костям. Остаться рядом, status обеих сторон. Leave/rejoin при уже мёртвой собаке, затем leave хоста. Без сессии обычная смерть мутанта, чистый save/load. При первом отказе остановить остальные проверки и прочитать лог.

Следующий шаг определяется результатом этого прогона; затем parent/создание/удаление и классификация событий. B1.2 не завершён, common_world/atomic ограничения не сняты.

## Результат, 20 ноября 03:29

Пользователь сообщил «Всё прошло». Архив `.graphify-build/b12-mirror-death-acceptance`: host.log 449001 bytes, client.log 370297 bytes, SHA256 manifest и chains.json.

Логи содержат один вход, snapshot1/base73. Все 278 диапазонов captured/apply/ACK совпадают, соседние after/head непрерывны, итоговый head593. Одна строка `mirror death applied=1 verified=1 lua_callbacks=0`; переход применён в диапазоне after561/head566. После него подтверждены ещё 20 диапазонов; scalar readback показывает dead=1, InMap/protocol15 сохраняется. Release applied593/journal593/retained1, клиент выгрузил mirror при завершении сессии. Ошибок rejected/timeout/unexpected CJR2/restore failed/tail lost/FATAL/SCRIPT ERROR/stack trace нет.

Физическое тело визуально и полный запрошенный сценарий подтверждены пользователем. В доступных логах второго входа и снимка с dead_dogs>0 нет: rejoin к трупу и одиночный save/load здесь отмечены только по ответу пользователя, не как доказанная логами ветка. Предыдущие .bkp относятся к protocol14.

Подшаг применения смерти принят. Новые lives, parent/ownership, создание/удаление, полный лут и сглаживание не объявляются готовыми.
