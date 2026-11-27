# B1.1 — spawn_id и обработка отказа создания групп

16 ноября 2026. Реализовано и установлено в три копии, protocol=10. Native/Lua-тесты и сборка PASS; пользователь подтвердил весь запрошенный прогон, подшаг принят. common_world=0.

## Логи приёмки

Клиентский лог от 16 ноября 17:03:14, хостовый — 17:03:13. Два attach/materialization/detach. Первый вход: records=observed=26295, complete=1, common=live=1541, unavailable=0; planned=local_online=1519, unresolved=0, applied=1, failed=0. Повторный вход: initial online=planned=1523, applied=1. В обоих входах spawn_id blocked=0: специальный overload в этом игровом сценарии не исполнялся, его отказ подтверждён native-стендом. Runtime_bolt_allowed=34 на каждом входе. В обоих unload scheduled/think/visibility/memory=0, spawn_root=0. Spawn_attached=23/release=17 — счётчики разрешённых путей, не доказательство общего root-запрета. Поиск FATAL/SCRIPT ERROR/stack trace/Lua error в обоих логах совпадений не дал. Пользователь подтвердил население, набор, личные действия, повторный вход/выходы и одиночную регрессию.

## Изменения и границы

Lua overload `alife():create(spawn_id)` теперь отказывает на зеркале до поиска вершины spawn-графа, выделения объекта/id, регистрации и callbacks. Это отдельная фабрика, ранее обходившая spawn_item. Guard зависит от активного registry gate, не от готовности bindings; после транспортного cleanup он остаётся закрытым до реальной выгрузки реестра. На хосте/в standalone поведение прежнее. Счётчик: `coop spawn_id blocked=N policy=authority_only`.

Внутренняя фабрика `CALifeSimulatorBase::create` не изменена: она также нужна обычной инициализации мира. Снимок загружается прежним путём. Создание стартового набора по секции с родителем не проходит через overload spawn_id.

В `sim_board:create_squad`, `create_squad_at_named_location` и `sim_squad_scripted:add_squad_member` добавлен ранний возврат nil, если alife_create не создал объект. Регистрация группы/участника и callbacks после такого отказа не исполняются. В create_npc оба цикла уже проверяют id от add_squad_member перед добавлением в список. Успешные ветки не менялись.

**Root-спавн по имени секции ещё не запрещён целиком.** Эта сборка закрывает конкретный spawn_id-вход и готовит три вызывающие функции. Возврат nil из create_squad требует проверки его внешних потребителей (квесты/компаньоны и другие вызовы); добавленные проверки не являются гарантией безопасности всех вызывающих цепочек. Личные предметы без владельца (например, создаваемый контейнер), мирные предметы и популяция должны получить явную политику до расширения запрета. Старые ограничения try_respawn/fill_start_position, attached и fresh server spawn сохранены.

## Проверки

- `Docs/test-b11.ps1`: PASS, `.graphify-build/b11-spawn-id-tests.txt`. Новый тест извлекает целиком настоящую Lua C++ wrapper-функцию и guard. Проверяет отказ до graph lookup/фабрики даже для неверного id, неизменность хоста/standalone, счётчик, удержание запрета при cleanup и восстановление после unload. Внутренняя фабрика заменена наблюдаемой заглушкой; это не полный игровой тест её побочных эффектов.
- `Docs/tests/test-b11-squad-nil.py`: PASS, `.graphify-build/b11-squad-nil-results.txt`. Исполняет три полные Lua-функции с nil/успешным результатом фабрики: отсутствие регистрации, создания участников и callbacks при отказе, сохранение успешных результатов.
- `Docs/tests/test-b11-population-lua.py`: PASS, `.graphify-build/b11-spawn-id-population-results.txt`.
- `Docs/build-b0.cmd`: exit 0, `.graphify-build/b11-spawn-id-build.txt`. Прежние предупреждения сборки не устранялись этим подшагом.

## Установка и откат

Все три копии проверены по хешам. Exe SHA256 `1906627620951896EA1F5E487110C9CA68C0D277FB2B39927907FE3DEAF95E88`, размер 26774016. sim_board SHA256 `66D3D73CAA53E0CFD56639A9C259EFE53B9EC813A3CC1F9C36851FFE99A0449F`; sim_squad_scripted SHA256 `B077A0829F6B0E3517F6EEB142BBAB005ED0F15C147FEFE1575DF08E7247DF0E`. Полный установочный manifest `.graphify-build/b11-spawn-id-installed.json`.

Резервные копии: `Backups/2026-11-16-164245-before-spawn-id` и `Backups/2026-11-16-164555-before-spawn-id-install`. sim_squad_scripted — новый loose override: его прежнее отсутствие отражено в MANIFEST; откат удаляет этот override, возвращая архивный скрипт. Остальные файлы восстанавливаются по относительным путям.

Приёмка: новая игра на Кордоне с населением → host → клиент из меню, набор/InMap, личные вещи/болт, реплики, status, leave/rejoin и leave хоста. Вне сессии — новая игра с населением, save/load и переход. Нулевой spawn_id blocked нормален: overload специально проверен стендом, обычный игровой сценарий может его не вызывать.
