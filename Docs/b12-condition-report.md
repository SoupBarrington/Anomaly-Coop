# B1.2.2 — изменения состояния аптечки

17 ноября 2026. Подключена запись condition точной секции medkit после CInventoryItem::SetCondition и ChangeCondition. Protocol=10/common_world=0, только наблюдение; игровой прогон принят.

## Реализация и границы

Начальная таблица/SelectedReady уже содержали condition, но последующие изменения не записывались. SetCondition вынесен из inline в cpp: сначала прежнее присваивание без clamp, затем наблюдение. ChangeCondition сохраняет прежние сложение и clamp [0,1], затем сообщает окончательное значение. Это также покрывает Hit предмета, который вызывает ChangeCondition. Setter не получает новых ограничений и не меняет разрешения зеркала.

Runtime берётся через cast_game_object(): базовый/ещё не построенный предмет может вернуть nullptr, разыменования m_object не добавлено. Наблюдатель проверяет активный авторитетный журнал, exact runtime pointer, getDestroy, точную секцию runtime/server, host_life и конечность float. Владение и карта фильтруются как для remaining uses: личные actor inventory и другие карты не дают common State; отсутствие родителя/цикл/жизни/невалидный граф выставляют failed. Повтор значения не даёт записи; A→B→A сохраняет оба изменения.

Payload State v1/tag4: два байта заголовка и float32 little endian, 6 bytes. Status coverage содержит medkit_condition, последняя такая запись печатает числовое значение. Передачи клиенту пока нет. Этот payload не разрешает импорт сам по себе: Scope/жизнь/common domain и разрешённые пути применения будут проверяться при B1.2.4.

Конструктор, net_Spawn и load по-прежнему имеют прямые начальные присваивания: их итог читает baseline/SelectedReady после создания. Отдельной гарантии произвольного повторного load уже живого объекта этот подшаг не даёт. max_uses задаётся конфигурацией в Load, публичного runtime setter нет. Полная согласованность сохранения, завершённая смерть и её физическое состояние ещё не реализованы.

## Проверки

Docs/test-b12.ps1: **193 journal + 147 checkpoint + 134 native capture + 213 baseline = 687 PASS**, плюс два сценария бюджета. Стенд извлекает настоящие SetCondition, ChangeCondition и наблюдатель из cpp. Проверены окончательные значения/формат, no-op, A→B→A, clamp для ChangeCondition и отсутствие clamp для SetCondition, личный владелец, другая карта/секция/указатель, getDestroy, missing/cyclic parent, missing life и новое поколение, NaN, standalone и nullptr от cast_game_object. Docs/test-b11.ps1 PASS, вывод .graphify-build/b12-condition-b11-tests.txt.

Бэкап исходников: Backups/2026-11-17-220304-before-medkit-condition. Сборка: .graphify-build/b12-condition-build.txt. Lua не менялась.

## Игровая проверка

Чистый Кордон/host → клиент из меню, набор/InMap. На обеих сторонах использовать личную аптечку, выбросить/подобрать вещь, status; затем leave/rejoin клиента и leave хоста. Вне сессии — лечение, чистый save/load. Ожидается journal failed=0; личная аптечка исключена из common State, поэтому специально добиваться tag4 в игре не требуется — положительный путь проверен native-стендом.

Полная сборка exit=0. Установлено во все три копии: SHA256 5BF43599B3DFABD1B179A284DA07C238D6B55D76F9CD541F2F284F246A66761E, bytes=26826240. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-17-220645-before-medkit-condition-install. Manifest: .graphify-build/b12-condition-installed.json. Игровая приёмка пройдена; результаты ниже.


## Приёмка 17 ноября, 22:17

Пользователь подтвердил весь запрошенный прогон. Проверены логи Game (22:17:52, 415403 bytes) и Game copy (22:17:52, 549957 bytes): host journal active=1/sequence=2/failed=0/save_rejected=0, coverage содержит medkit_condition. Оба baseline valid=1, dogs=0/medkits=5 (420 bytes). На клиенте journal active=0/failed=0 — ожидаемо.

Материализация двух входов applied=1, online/planned=1472 и 1475. Status bindings records=observed=26582, complete=1, common=live=1499, unavailable=0; materialization unresolved=0/failed=0. Две выгрузки mirror audit. Поиск FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/! coop — без совпадений. Лечение и одиночный save/load подтверждены пользователем. Положительный tag4 в этом игровом прогоне не подтверждён и не требовался: личные аптечки исключены; actual setter/observer проверены native-стендом. Подшаг принят, B1.2.2 остаётся открытым.
