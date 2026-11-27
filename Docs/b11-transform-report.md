# B1.1 — прямые изменения трансформации, модели и upgrade

17 ноября 2026. Native-тесты и сборка PASS. Exe установлен в три копии, protocol=10; пользователь подтвердил весь запрошенный прогон, подшаг принят. common_world=0.

Защита coop_world_block_local_state добавлена в SetNpcPosition, ForceSetPosition, ForceSetRotation, ForceSetAngle и set_visual_name до первого изменения/отправки события. Использует принятую проверку текущего runtime pointer и жизни общего объекта; личный actor/предмет и standalone сохраняют обычный путь. В серверный state preflight добавлены GE_CHANGE_POS, GE_CHANGE_VISUAL и GE_INSTALL_UPGRADE до receiver->OnEvent. Отказы учитываются существующим `coop direct_state protected_blocked`.

Тесты `Docs/test-b11.ps1` PASS, `.graphify-build/b11-transform-tests.txt`: извлечённые реальные префиксы пяти методов не достигают наблюдаемой границы мутации для общего объекта, достигают для actor и после cleanup. Положение guard относительно первого изменения проверено по исходникам. Серверный реальный preflight проверен для всех пяти state-событий. Полные physics/model методы не исполнялись на native-стенде, поэтому тест не доказывает корректность их визуального поведения в игре. Предыдущие тесты жизни/id, личных исключений и cleanup также прошли.

Сборка `Docs/build-b0.cmd` exit 0, `.graphify-build/b11-transform-build.txt`. Известные предупреждения сборки этим подшагом не исправлялись. SHA256 exe `CB600744AD094EE9CB34381F268C55D4C0FEA6B905BA38741F7B80B98EDCCE31`, размер 26780672; хеш сверён в трёх копиях. Lua не менялся.

Backups: `2026-11-17-042546-before-transform-state` (исходники), `2026-11-17-042713-before-transform-install` (exe). MANIFEST содержит относительные пути и хеши. Установка: `.graphify-build/b11-transform-installed.json`.

Граница: прямые C++/сырые серверные setters и callback до регистрации runtime pointer не объявляются закрытыми. Следующий подшаг — net_spawn выбранного мутанта и предмета: сохранить необходимую регистрацию/визуальное создание, проверить самостоятельную коррекцию позы и скриптовые callbacks до включения B1.2. Синхронизация изменений модели/upgrade ещё не реализована.

Приёмка: чистый Кордон/host, клиент из меню, набор/InMap, положение NPC/мутантов, управление и реплики; личная смена экипировки, стрельба, тайник. Status, leave/rejoin, leave хоста; без сессии — обычное движение/поведение NPC, чистый save/load и переход. Счётчик direct_state не доказывает вызов именно новых методов; он общий с ранее принятыми guard.

## Логи приёмки

Оба лога от 17 ноября 04:31:22. Два attach/materialization/detach. Первый вход: records=observed=26421, complete=1, common=live=1534, unavailable=0; planned=local_online=1512, unresolved=0, applied=1, failed=0 в обоих status. Direct_state protected_blocked=30 на первом входе, 29 на втором: счётчик общий, отдельное срабатывание новых transform-методов из него не следует. Создан личный inv_backpack id=1133, life=26438, source=1117; spawn_root=1 соответствует этому разрешённому пути. Повторный вход: online=planned=1524, applied=1, spawn_root=0. Scheduled/think/visibility/memory=0 в обоих unload. Поиск FATAL/SCRIPT ERROR/stack trace/Lua error в обоих логах совпадений не дал. Пользователь подтвердил весь запрошенный игровой прогон; полная синхронизация состояния и callbacks до runtime-регистрации остаются вне этой приёмки.
