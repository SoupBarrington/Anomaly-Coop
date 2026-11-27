# B1.2.2 — отметки записи внутри save-callback

18 ноября 2026. Добавлено наблюдение входов записи выбранных объектов во время активного контроля полей. Protocol=10/common_world=0, atomic=0; игровая приёмка пройдена.

## Реализация

coop_world_block_local_state и coop_world_block_state теперь перед прежней политикой зеркала уведомляют co-op capture. Наблюдение не меняет возвращаемое значение guard, не блокирует действие хоста, не выдаёт разрешений клиенту и не создаёт новый сетевой State. Оно только помечает текущий снимок как непригодный. Действие callback продолжает выполняться; rollback мира не выполняется.

Local hook проверяет текущий runtime pointer, затем разрешает серверный объект. Server hook требует точного текущего указателя registry и совпадения local id с исходным выбранным списком. Если id уже соответствует новой жизни, снимок прежней жизни всё равно отклоняется. Stale/provisional указатель не приписывается другому объекту. Неподдержанные/невыбранные объекты не помечаются. Вне capture или до эталона после ClientSend уведомления неактивны.

В текущем коде local guard охватывает скриптовые setters здоровья/condition/uses, позиции/поворота/модели, KillEntity и другие уже принятые B1.1 входы состояния. Server guard используется в offline kill и серверных GE_DIE/GE_ASSIGN_KILLER/GE_CHANGE_POS/GE_CHANGE_VISUAL/GE_INSTALL_UPGRADE до OnEvent. Это не перехват всех сырых серверных properties.

Дополнительно changed-notifications dog health, medkit uses и medkit condition вызывают local capture hook **до** раннего исключения личного инвентаря из общего журнала. Поэтому прямой native ChangeCondition/SetCondition и UseBy у личной аптечки также не могут скрыть A→B→A от capture. Без изменения значения эти notifications отметку не добавляют. Вход guard, напротив, является консервативной отметкой попытки: setter того же значения тоже может отклонить снимок.

Отказ остаётся sticky, сравнение полей на выходах callbacks его не снимает. Счётчик capture writes attempts накапливает наблюдаемые входы с насыщением u64; один setter может пройти guard и notification, поэтому это не число уникальных мутаций. Кэш/счётчик сбрасываются новой попыткой и Scope, после cleanup остаётся диагностика последней попытки. Phase=state_write сообщает первую обнаруженную попытку для выбранной жизни.

## Пределы и следующий шаг

Закрыт ABA через перечисленные входы, в том числе без common journal sequence для личного предмета. Но тест прямого присваивания поля без hook по-прежнему демонстрирует, что универсального обнаружения ABA нет. Прямые CSE properties/ссылки на векторы, native записи и неподдержанные объекты, влияющие на сохранение, требуют отдельной проверки. Следующий конкретный шаг — аудит Lua-экспорта CSE полей выбранных объектов и доступных по ссылке изменений; затем связь runtime/native/scoc в итоговом cut. Atomic=1 не заявлен.

## Проверки

Docs/test-b12.ps1: **843 PASS** (193 journal +147 checkpoint +219 native capture +248 baseline +20 boundary +16 callback faults), плюс два сценария бюджета. Настоящие capture hooks извлечены из cpp. Проверены uses/condition A→B→A у личной аптечки с неизменной common sequence, server write ABA, same-value консервативная отметка, stale server/runtime, неподдержанный actor, смена жизни, inactive/solo и насыщение счётчика. Действительное значение uses возвращается к исходному — действие не блокируется, но capture_failed сохраняется.

B1.1 PASS: .graphify-build/b12-capture-writes-b11-tests.txt. В mirror-policy fixture capture hooks являются no-op (снимок неактивен); прежние реальные guards/setters проверяются на сохранение разрешений/отказов. Активный capture проверяет отдельный B1.2 native fixture.

Бэкап: Backups/2026-11-18-195804-before-capture-writes. Сборка: .graphify-build/b12-capture-writes-build.txt. Lua не менялась.

## Приёмка

Чистый Кордон/host рядом с dog_weak; клиент из меню. Набор/InMap, status обеих сторон, личная аптечка и смена экипировки вне сохранения, leave/rejoin и leave хоста; вне сессии clean save/load. Ожидается capture writes attempts=0, capture fields failed=0, boundary accepted=1. Намеренно менять поля из save-callback в игре не требуется — это проверено стендом. При отказе входа сообщить первый сбой и сохранить лог.

Полная сборка exit=0. Установлено во все три копии: SHA256 82D2B702EDC33B6B0DC799E97E79EE723F642BD1C0D99B1A229520FAFF1B5771, bytes=26837504. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-18-200028-before-capture-writes-install. Manifest: .graphify-build/b12-capture-writes-installed.json. Игровая приёмка пройдена; результаты ниже.


## Приёмка 18 ноября, 20:06

Пользователь подтвердил весь запрошенный прогон. Логи Game (20:06:22, 416612 bytes) и Game copy (20:06:23, 279177 bytes): host capture writes attempts=0; fields objects=5/checks=1171/reads=5855/failed=0; callbacks failures=0; journal active=1/sequence=1188/failed=0/save_rejected=0. Снимок unchanged=1/baseline_valid=1/accepted=1/atomic=0, CSB2 dogs=1/medkits=4/dead_dogs=0, 485 bytes.

Client materialization online=planned=1506/applied=1/unresolved=0/failed=0; bindings records=observed=26141/complete=1/common=live=1526/unavailable=0. Capture counters клиента нулевые. Текущие логи показывают один welcome и одну выгрузку/удаление реплик. Повторный вход и одиночный save/load подтверждены пользователем, но второй успешный вход в этих файлах отдельно не представлен.

Перед успешным соединением в клиентском логе есть connect failed 10061 (TCP connection refused); далее menu connected и успешная загрузка. Причина первоначального отказа по этим строкам не устанавливается; это до передачи снимка, не отказ новой проверки capture. FATAL ERROR/SCRIPT ERROR/stack trace/Lua error и ошибок захвата не найдено. Подшаг принят; atomic=0 сохраняется.
