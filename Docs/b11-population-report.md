# B1.1 — скриптовый респавн и начальное население

## Подшаг принят — 16 ноября 2026

Пользователь подтвердил весь запрошенный прогон, включая население новой игры хоста, повторный вход, выходы и одиночную регрессию. Клиентский лог от 11:46:23 содержит два attach/applied/detach. Первый вход: records=observed=26438, complete=1; common=live=1513, unavailable=0; planned=local_online=1507, unresolved=0, applied=1, failed=0 до и после прогулки.

Population blocked вырос 726→4163, при unload=4231. Spawn_root=0 во всех status/unload, вместо прежних 12 на вход. Повторный вход: initial online=planned=1513, applied=1; population blocked=438, spawn_root=0, корректный detach. Scheduled/think/visibility/memory=0 в обоих unload. Spawn_attached=18/release=17 относятся к оставшимся разрешённым путям, включая личный набор; новых root-сущностей в наблюдаемом пути нет. Фатальных/Lua ошибок в проверенном файле не найдено.

Результат подтверждает устранение наблюдавшегося самостоятельного респавна в этом сценарии. Он не доказывает запрет всех иных root/direct spawn или callbacks. Population blocked считает отклонённые вызовы источника, а не число предотвращённых групп/существ: некоторые вызовы в штатном режиме не создали бы ничего.

Извлечение: `.graphify-build/b11-population-game-results.txt`. Принятый exe SHA256 `31012797507E0CA3560C5439146B2B98E1252336027B0BDEEFF4841ED18BB4C2`, smart_terrain/sim_board overrides из metadata. Следующая работа — аудит оставшихся прямых spawn и script callbacks, уточнение границы готовности B1.1 перед B1.2. common_world=0, полная синхронизация мира ещё не реализована.

Ниже — история реализации до приёмки.

---

16 ноября 2026. После принятой защиты прямого удаления/очистки. Protocol=10, common_world=0; игровая приёмка ожидается.

## Найденный путь и граница доказательства

Штатный smart_terrain.se_smart_terrain:update вызывает try_respawn. Тот вызывает callback on_try_respawn, меняет last_respawn_update, выбирает секцию и вызывает SIMBOARD:create_squad. Sim_board создаёт root-объект группы через alife_create, а sim_squad_scripted:create_npc/add_squad_member создаёт участников тоже как root. Это обход offline scheduled на уровне источника действий: для остановки респавна нельзя полагаться только на низкоуровневый планировщик.

В предыдущем логе были simulation_cat/кошки и simulation_boar/кабаны, по 12 root spawn за вход. Этот штатный путь может создавать такие сущности, но конкретный вызывающий стек предыдущих 12 событий лог не записал. После патча сравниваем root-spawn в реальном прогоне; если они останутся, искать следующий источник, а не объявлять общий root запрет готовым.

## Изменение

В Lua-модуль coop экспортирована функция population_allowed. Она возвращает false, пока активен registry gate зеркала, и учитывает отклонённую попытку в `coop population blocked=N policy=authority_only`. В standalone/на хосте возвращает true. После transport cleanup запрет остаётся до реальной выгрузки реестра, чтобы callback выгрузки не породил новую популяцию.

Два ранних вызова поставлены в штатные скрипты:

- smart_terrain:try_respawn — до on_try_respawn, выбора группы, изменения таймера/числа созданных групп, а также ветки вертолёта.
- sim_board:fill_start_position — до callback начального заполнения и флага start_position_filled; клиент не заполняет мир поверх снимка.

Нет возврата nil в середине create_squad/create_npc: весь вызов источника прекращается до выделения первой сущности. Предыдущие личный набор и runtime предметы этим API не затрагиваются. Если старый exe не экспортирует coop.population_allowed, скрипты используют прежнее поведение; это удобство отката, не гарантия совместимости разных сборок в одной сессии.

Канонические overrides: `Docs/runtime/b11/smart_terrain.script`, `sim_board.script`. До установки loose-файлы в трёх копиях отсутствовали. Остальной текст штатных скриптов сохранён побайтно.

## Проверки

34 группы компонентов и прежние native tests PASS; настоящая функция API проверена на standalone, mirror, cleanup до unload и восстановление после unload. `.graphify-build/b11-population-tests.txt`.

`Docs/tests/test-b11-population-lua.py` исполняет полные настоящие Lua-функции в minilua с моделями движковых зависимостей. Проверены: отказ до любых callback/timer/counter изменений; разрешённый респавн одной группы с обновлением счётчика; разрешённое начальное заполнение; fallback старого exe. `.graphify-build/b11-population-lua-results.txt`. Это не тест всего smart_terrain:update: его job/faction callbacks остаются вне этих двух guards.

Резерв исходников: `Backups/2026-11-16-111003-before-population-gate/MANIFEST.txt`. При откате убрать новые smart_terrain/sim_board loose overrides и восстановить сохранённый exe. Ранее установленные death_manager/itms_manager остаются прежними.

## Приёмка и дальнейшая работа

Сборка завершилась с кодом 0 (`.graphify-build/b11-population-build.txt`), прежние предупреждения остаются. Exe и два новых скрипта установлены и сверены в Game, Game copy, Game copy 2. Exe: 26770432 байта, SHA256 `31012797507E0CA3560C5439146B2B98E1252336027B0BDEEFF4841ED18BB4C2`. Хеши скриптов/метаданные `.graphify-build/b11-population-installed.json`; резерв принятого exe `Backups/2026-11-16-111226-before-population-exe`. Игровой результат ожидается.

Чистая новая игра хоста на Кордоне (проверка начальной популяции), host, вход клиента из меню, набор/InMap. Status сразу и после прогулки/ожидания 30–60 секунд; затем leave/rejoin и leave хоста. Сравнить root spawn и population blocked, сохранность привязок/online. Без сессии — новая игра с NPC/мутантами, save/load и переход. Нулевой blocked при отсутствии вызова источника не доказывает проблему; главное — исчезли ли прежние root-spawn и не сломана ли популяция хоста.

Прямой create_squad из иных игровых/отладочных скриптов, add_squad_member, root spawn предметов, native Process_spawn и прочие callbacks пока не авторизованы этим изменением. B1.1 не завершён; общий мир/подтверждённые действия ещё впереди.
