# B1.2.2 — серверное Lua-свойство condition

18 ноября 2026. Закрыт прямой setter CSE_ALifeInventoryItem.condition во время capture. Protocol=10/common_world=0/atomic=0. Игровая приёмка пройдена.

## Изменение

После прежней проверки диапазона setter вызывает coop_world_capture_state_write(item->base()), затем выполняет прежнее присваивание. Getter не изменён. При активном захвате выбранного зарегистрированного объекта даже запись того же значения отклоняет снимок; A→B→A внутри одного callback тоже оставляет отказ. Значение продолжает записываться, мир не откатывается, новый общий State не создаётся. Вне capture поведение прежнее. Отклонённые прежним валидатором значения не отмечают запись. Валидация NaN в этом подшаге не менялась.

Тонкий вызов и include ограничены XRGAME_EXPORTS. По vcxproj файл экспортов компилируется в xrGame (обычный и vs2022 проекты); новые зависимости в сборках без XRGAME_EXPORTS отсутствуют. Это наблюдение снимка, не новая политика блокирования mirror и не применение состояния на клиенте.

## Результат аудита и оставшаяся граница

CSE creature health экспортирован getter-методом; level/game vertices — readonly. Но CSE_Abstract.position/angle экспортированы def_readwrite, а Fvector имеет изменяемые компоненты и методы. Ссылку можно сохранить и изменить позже; замена getter на копию сломала бы существующую Lua-семантику. Эти пути остаются открытыми, включая ABA внутри callback. Также требуют аудита packet STATE_Read/UPDATE_Read, torso и другие изменяемые серверные поля. Универсальная атомарность не заявляется.

Следующий шаг: определить и реализовать контроль записей через Lua-векторы без изменения ссылочной семантики; затем продолжить проверку связи runtime/native/scoc итогового снимка. B1.2.2 остаётся открытым.

## Проверки

Docs/test-b12.ps1: 858 PASS (193 journal +147 checkpoint +234 native capture +248 baseline +20 boundary +16 callback faults), два сценария бюджета поз. Из исходника извлекаются настоящий getter/setter и capture hook. Проверены чтение без отметки, серверный condition ABA при неизменной journal sequence, sticky отказ, недопустимый диапазон, запись того же значения, отсутствие capture, фаза до контроля полей, stale pointer и невыбранный объект. Docs/test-b11.ps1: PASS.

Исходник сохранён перед правкой: Backups/2026-11-18-201147-before-server-condition. Логи проверок: .graphify-build/b12-server-condition-tests.txt и b12-server-condition-b11.txt. Полная сборка и установка — см. запись ниже после завершения.

Полная сборка exit=0. Установлено во все три копии, SHA256=7BE50AE17B8F500AFA6B861C92BDEBAF1408D94CCEDEDD3C530009FAE515073F, bytes=26837504. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-18-201313-before-server-condition-install. Manifest: .graphify-build/b12-server-condition-installed.json. Игровая приёмка пройдена.

## Приёмка 18 ноября, 20:17

Пользователь подтвердил весь прогон. Логи Game (20:17:33, 417991 bytes) и Game copy (20:17:34, 553340 bytes) подтверждают два успешных входа и две выгрузки клиента. Оба снимка: boundary unchanged=1/baseline_valid=1/accepted=1, atomic=0; CSB2 dogs=0/medkits=4, 396 bytes. В status хоста capture callbacks failures=0, writes attempts=0, fields objects=4/checks=1164/reads=4656/failed=0; journal active=1/sequence=3/failed=0/save_rejected=0. Это status первой попытки; отдельные счётчики второй попытки в логе не выведены.

Клиент: bindings records=observed=26408/complete=1/common=live=1506/unavailable=0; materialization applied=1/failed=0/unresolved=0. Два применения плана: online=planned=1484 и 1483. FATAL ERROR/SCRIPT ERROR/stack trace/Lua error и connect failed в проверенных логах не найдены. Одиночный save/load и использование аптечки подтверждены пользователем. Подшаг принят; следующий — изменяемые Lua-векторы, B1.2.2 открыт.

Уточнение следующего подшага: настоящий Lua/luabind-стенд показал, что def_readwrite position возвращает копию, а не ссылку. См. b12-vector-writes-report.md; прежнее предположение о local p=se.position как alias исправлено.
