# B1.2.2 — первый подключённый источник успешных мутаций

17 ноября 2026. Реализован и установлен **частичный capture числа использований medkit**. B1.2.2 целиком не завершён, catch-up/импорт не включены, protocol=10/common_world=0. Игровая регрессия подтверждена пользователем; логи проверены 17 ноября.

## Изменения

`eatable_item.h/.cpp`: SetRemainingUses вынесен из inline в cpp. Проверяет допустимое/изменившееся значение и existing mirror guard, затем присваивает и вызывает committed hook. Это также закрывает прямой Lua export CEatableItem::SetRemainingUses из eatable_item_script.cpp, обходивший защиту CScriptGameObject. UseBy уведомляет после расходования и завершающего обновления condition. Отказ setter и неизменное значение не создают запись. Прежняя семантика decrement (включая существующее сравнение u8 с -1) оставлена; исправление infinite uses не входит в этот шаг.

`coop_world.cpp/.h`: Journal начинает работать только для авторитета при host, привязан к текущему CALifeObjectRegistry. Hook принимает только точную секцию medkit и текущий runtime pointer из Level.Objects, серверную секцию и жизнь из registry. Проверяет цепь родителей; инвентарь актёра/ASPLAYER и другая карта исключены. Неизвестный родитель, цикл или отсутствующая жизнь известного объекта переводят capture в failed. Private payload `{1,1,after}` означает версию 1, поле remaining uses, абсолютное значение; в сеть он не передаётся. Область пока не покрывает постоянную идентичность личных контейнеров вне actor ancestry — это нельзя использовать как завершённую классификацию всего имущества.

`coop_session.cpp`: begin после получения Scope при host; end при become_idle; дополнительно end при уничтожении связанного registry. Отключение клиента на живом хосте и временные coop_world_cleanup/Pair::clear журнал не очищают. Status выводит `coop journal active/sequence/records/bytes/failed/save_rejected coverage=medkit_uses partial=1`.

Снимок сравнивает sequence до/после save и отклоняется при наблюдённой мутации/failed capture. Это только частичная защита: отсутствие изменения sequence **не доказывает** атомарность позы/здоровья/жизненного цикла или Lua script-state. При отказе работает прежний путь завершения неудачного входа; автоматический повтор снимка пока не добавлен.

Конструктор, Load и load(IReader) записывают начальные uses напрямую; это относится к ещё не реализованному capture создания/загрузки объекта. Незавершённое покрытие не скрывается за флагом MirrorReady.

## Проверки

`Docs/test-b12.ps1`: **193 journal + 147 checkpoint + 21 native medkit = 361 PASS**. Native-стенд извлекает настоящую committed-функцию, полный setter и хвост UseBy; для UseBy не эмулирует предварительное лечение/boosters. Проверены изменение после присваивания, noop/invalid/mirror refusal, decrement, A→B→A, точная секция, runtime pointer, actor ancestry, другая карта, новый life, missing parent/cycle/life и отсутствие сессии. MSVC `/W4 /WX`; для старого signed/unsigned сравнения в хвосте UseBy отключён C4389.

`Docs/test-b11.ps1` PASS, лог `.graphify-build/b12-medkit-b11-tests.txt`. Полная DX11-AVX сборка exit=0, `.graphify-build/b12-medkit-build.txt`; прежние предупреждения линкера LNK4006 присутствуют. Факт save-callback мутации ещё не воспроизведён внутри настоящего игрового save; native A→B→A подтверждает учёт setter, не полную согласованность снимка.

## Установка и приёмка

Исходники до правки: `Backups/2026-11-17-122527-before-medkit-journal`. До установки: `Backups/2026-11-17-122844-before-medkit-journal-install`. Новый exe во всех трёх копиях, SHA256 `A77CD9E67420793551483F1BC5D53C95521A8D58BFC1F0E782B8EFE0103BC785`, размер 26787840. Manifest `.graphify-build/b12-medkit-installed.json`. Lua не менялась.

Нужна регрессия: host/вход из меню, личная аптечка на обеих сторонах, status, leave/rejoin, выход хоста; без сессии аптечка и чистый save/load. Sequence может остаться 0: личная аптечка намеренно исключена из common capture. Не требуется искать и принудительно менять общую аптечку ради ненулевого счётчика.

Далее: после приёмки прочитать логи, затем расширять capture на состояние/жизненный цикл выбранных объектов и save-callbacks. До завершения покрытия не прикреплять checkpoint к wire как доказанную согласованную границу.

## Результат игровой приёмки

Пользователь подтвердил весь запрошенный прогон без пропусков: «Всё прошло». Логи хоста от 17 ноября 12:58:29 и клиента от 12:58:26. Хост: два запуска host, три успешных снимка, два session close. Клиент: три materialization с online=planned 1492/1503/1501 и три detach при выгрузке. В двух status bindings complete=1, records=observed 26235/26356, common=live 1509/1525, unavailable=0; materialization applied=1, failed=0, unresolved=0. Journal на клиенте active=0, failed=0, save_rejected=0, partial=1 — ожидаемо для зеркала.

В логе хоста строки journal status отсутствуют, поэтому host active=1 и его sequence этим логом отдельно не подтверждены. Не найдено FATAL ERROR, SCRIPT ERROR, stack trace, Lua error, отказа snapshot или сообщений ! coop. Упоминания modxml_lua_fatal_window — имена загруженных файлов, не ошибки. Эта приёмка подтверждает отсутствие замеченной регрессии, но не исполнение capture общей аптечки или отказа save при мутации; эти границы остаются в native-проверках/будущем целевом прогоне. Подшаг принят, B1.2.2 в целом остаётся открытым.