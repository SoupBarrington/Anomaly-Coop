# B1.2.2 — завершение Die выбранной собаки

17 ноября 2026. Реализовано внутреннее наблюдение конца CBaseMonster::Die для точной dog_weak. Protocol=10/common_world=0, игровой прогон принят.

## Точка захвата

CAI_Dog наследует CBaseMonster и не переопределяет Die. В начале CBaseMonster::Die снимается прежний билет Scope/local id/host_life/runtime pointer; в самом конце вызывается наблюдатель. Между этими точками проходят critical_finalize, ауры, inherited::Die, Lua eDeath, character_physics_support()->in_Die(), звук, удаление из squad, grouping и controlled callback. Поведение этих операций не меняется, наблюдатель не вызывает их повторно.

После callbacks повторно разрешаются runtime и server object. Проверяются Scope, exact pointer, getDestroy, online, host_life, точные runtime/server секции и тип сущности. Сохранённый указатель только сравнивается. Удалённая/заменённая/уже offline жизнь пропускается, запись чужому поколению не достаётся. Если callback уничтожил объект, этот путь не обещает отдельную Death перед RegistryRemove.

Запись допустима при AlreadyDie() и конечном здоровье <=0. Простое отрицательное здоровье не является доказательством завершения Die; callback, вернувший положительное здоровье, также не даёт Death. Неожиданный тип/NaN выставляют journal failed.

State v1/tag5, 18 bytes: версия/тег, итоговое float32 health, u32 GetLevelDeathTime, u64 GetGameDeathTime, little endian. Это часы хоста, не клиентские локальные часы. Сетевой импорт ещё не включён. Жизнь записывается один раз; повторный Die не создаёт второй факт. Набор записанных жизней очищается при RegistryRemove и завершении/начале Scope, но не при временной очистке снимка. Воскрешение той же жизни не входит в текущий контракт; новый объект получает новую жизнь.

Status: coop dog_death emitted/tracked mode=observe; coverage содержит dog_death; последняя запись этого типа печатает здоровье и оба времени. Агрегированный emitted сохраняется после удаления тела до завершения Scope.

## Пределы готовности

Это завершение синхронного Die, не окончание движения/разрушения physics shell и не сериализация ragdoll, анимации или лута. Другие секции не покрыты. Начальная CSB1/SelectedReady пока содержит health, но не death times: расширение начальных выбранных полей и согласование порядка с жизнью/удалением остаются обязательными до catch-up/import. Поздний вход сейчас использует прежний native save protocol=10, новый payload клиент не применяет. B1.2.2 не завершён.

## Проверки

Docs/test-b12.ps1: **193 journal + 147 checkpoint + 154 native capture + 213 baseline = 707 PASS**, плюс два сценария бюджета. Настоящий observer извлечён из cpp. Проверены health-only без Die, итоговые поля и u64 время, повтор, другая жизнь/Scope/runtime, getDestroy/offline/отсутствующий server, оживление callback, другая секция, отсутствие creature, NaN, новое поколение, очистка dedup через RegistryRemove, неактивный журнал. Source-order проверка подтверждает prepare до critical_finalize и commit после controlled callback. Полный движок callbacks/physics выполняется в игре, а не этим mock-стендом.

Бэкап: Backups/2026-11-17-221941-before-dog-death. Сборка: .graphify-build/b12-death-build.txt. Регрессия B1.1: .graphify-build/b12-death-b11-tests.txt. Lua не менялась.

## Приёмка

Чистый Кордон/host → Game copy из меню, набор/InMap. На хосте создать точную dog_weak и убить её, затем status обеих сторон. Ожидается host dog_death emitted>0, journal failed=0, на клиенте emitted=0. Смерть собаки пока не повторяется на клиенте. Проверить leave/rejoin клиента, leave хоста; без сессии обычную смерть NPC, лечение и чистый save/load. Повторно вызывать Die вручную не требуется: защита повтора проверена стендом.

Полная сборка exit=0, B1.1 PASS. Установлено во все три копии: SHA256 078572B40F17CBA7DF9A1B0B00D651A741422D0B50E5A485BDB8F27A705DEB1A, bytes=26829824. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-17-222155-before-dog-death-install. Manifest: .graphify-build/b12-death-installed.json. Игровая приёмка пройдена; результаты ниже.


## Приёмка 17 ноября, 23:47

Пользователь подтвердил весь запрошенный прогон. Логи Game (23:47:21, 417272 bytes) и Game copy (23:47:21, 552235 bytes): host dog_death emitted=2/tracked=2, journal active=1/sequence=125/failed=0/save_rejected=0. Положительный путь завершения Die выполнен на двух жизнях. Индивидуальные payload не были последней записью на момент status; их поля проверены native-стендом. На клиенте journal active=0 и dog_death emitted=0 — ожидаемо.

Оба baseline valid=1: сначала dogs=0/medkits=3 (268 bytes), затем dogs=2/medkits=3 (420 bytes). Материализация клиента applied=1, online/planned=1500 и 1509. Status bindings records=observed=26261, complete=1, common=live=1526, unavailable=0; materialization unresolved=0/failed=0. Две выгрузки mirror audit. Поиск FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/! coop — без совпадений. Одиночные смерть NPC, лечение и save/load подтверждены пользователем. Подшаг принят; B1.2.2 остаётся открытым.
