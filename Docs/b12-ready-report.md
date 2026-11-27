# B1.2.2 — выбранные поля после создания runtime

17 ноября 2026. Продолжение начальной таблицы: внутреннее наблюдение SelectedReady для dog_weak/medkit. Protocol=10/common_world=0, без передачи и применения на клиенте. Игровая приёмка подтверждена пользователем и логами.

## Поток и границы

В успешной ветке CLevel::g_sv_Spawn после net_Spawn снимается билет Scope + host_life + local id + runtime pointer. После client_spawn_manager callback, ownership и eNetSpawnAfter он ставится в очередь. Поля читаются только в следующем coop_tick, после возврата всего g_sv_Spawn, включая Game().OnSpawn. Неудачный net_Spawn ничего не ставит в очередь. Код не вызывает callbacks повторно и не меняет мир.

Перед чтением повторно разрешаются runtime и server object: проверяются Scope, жизнь, точный указатель, getDestroy и online. Сохранённый указатель служит только для сравнения. Удалённая/заменённая жизнь отменяется; фактический RegistryRemove также снимает её очередь. Повторы билета до чтения объединяются. Очередь ограничена 65535 жизнями, очищается при завершении/начале Scope, но сохраняется при временной очистке снимка. Ошибка чтения/журнала выставляет journal failed.

Используется прежний native reader начальной таблицы. Payload SelectedReady — её 76-byte строка: жизнь, родительская жизнь, вершины графов, root matrix, здоровье dog_weak либо condition/remaining/max uses medkit. Кодирование строки вынесено в write_selected_state; CSB1 не изменён. Родитель находится внутри payload, внешнее parent_life записи равно нулю. Это внутренний формат, не новый сетевой пакет.

Наблюдение охватывает также личные вещи и повторную материализацию существующей жизни при online-переходе. **SelectedReady не равен новому Spawn и не разрешает импорт common-объекта.** Классификация, сортировка зависимостей и согласование с предыдущими State/Parent при будущем импорте остаются обязательными. Уже существующие при host объекты покрываются начальной таблицей, билет задним числом не выдаётся. Offline создание без runtime остаётся RegistryAdd. Поля не заменяют native Spawn_Write/Lua, анимацию, физику и завершённую смерть; отсроченные скриптовые задачи после spawn не входят в синхронные callbacks. Общая атомарность save ещё не доказана.

Диагностика: coop selected_ready pending/emitted/cancelled mode=observe. На клиенте журнал неактивен и counters=0. Нулевой emitted на хосте допустим при отсутствии материализации выбранных секций после host, но не доказывает этот путь.

## Проверки

Docs/test-b12.ps1: 193 journal + 147 checkpoint + 113 native capture + 213 baseline = **666 PASS**, плюс два сценария бюджета поз. Новые actual-function тесты проверяют чтение изменённых callback-полей после постановки, повторную очередь, отсутствие повторной записи при пустом tick, destroy, другой runtime, другую жизнь, другой Scope, исчезнувший server, offline, личную attached аптечку, отмену через RegistryRemove, отсутствующую жизнь родителя и неактивный журнал. Call-site проверки сверяют положение prepare/queue относительно реальных spawn callbacks и capture перед pose в coop_tick; полный CLevel не исполняется mock-стендом.

Docs/test-b11.ps1 PASS. Исходники до правки: Backups/2026-11-17-214514-before-runtime-ready. Сборка: .graphify-build/b12-ready-build.txt. Lua не менялась.

## Игровой прогон

Хост на чистом Кордоне: host, затем прогулка к собакам, чтобы выбранные объекты появились online уже после начала журнала; status. Клиент из меню: набор/InMap, status; личная аптечка, leave/rejoin клиента и leave хоста. Без сессии чистый save/load. Ожидаются journal failed=0 и ненулевой host selected_ready emitted при реально созданных runtime выбранных секций. Если этого не произошло, нужен отдельный прогон пути, а не объявление его проверенным по отсутствию ошибок.

Полная сборка exit=0; установлено в Game, Game copy, Game copy 2. SHA256 630946200193467F3D450CF3C95C7B72AFDCE28A925C10D9434CB64AD4DB4B08, 26822144 bytes. Бэкап: Backups/2026-11-17-215105-before-runtime-ready-install; manifest: .graphify-build/b12-ready-installed.json. Игровой прогон принят 17 ноября; результаты ниже.


## Приёмка 17 ноября, 21:59

Пользователь подтвердил весь прогон, собак создавал самостоятельно. Логи Game (21:59:37, 419023 bytes) и Game copy (21:59:38, 557492 bytes): host selected_ready pending=0/emitted=2/cancelled=0; journal active=1/sequence=410/failed=0/save_rejected=0. Есть ручной spawn точной dog_weak (30720, 30976); счётчик агрегирован по выбранным секциям, не содержит индивидуальных payload. На клиенте журнал inactive, emitted=0 — ожидаемо.

Оба baseline valid=1, dogs=3/medkits=3, 6 строк/496 bytes. Материализация клиента 1518 и 1519 объектов applied=1, bindings complete=1 (26287 и 26207 записей); status common=1535/live=1535/unavailable=0/unresolved=0/failed=0. Две выгрузки mirror audit. Поиск FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/! coop — без совпадений. Одиночный save/load подтверждён пользователем. Подшаг принят; завершённая смерть и полная граница снимка ещё впереди.
