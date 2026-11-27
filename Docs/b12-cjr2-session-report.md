# B1.2 — CJR2 в bootstrap и InMap

20 ноября 2026. Protocol=14. Сборка установлена в три копии в 03:04; игровая приёмка подтверждена 03:11.

## Поведение

Клиент получает первый CJR2-диапазон после применения исходного CSB2, записывает его через накопленный planner и подтверждает точные checkpoint/after/head. После допуска в InMap хост сохраняет JournalWindowCursor и передаёт новые диапазоны с последнего applied ACK. Между захватами не менее 100 мс; один outstanding диапазон, до 16 фрагментов по 4096 bytes за tick, существующий bounded socket buffer/backpressure. При отсутствии новых событий диапазон не создаётся. Отправка/ожидание ACK/приём имеют общий предел 30 секунд на диапазон, не продлеваемый heartbeat.

Это непрерывный поток поддержанных State существующих dog_weak/medkit, не полная синхронизация мира. Lifecycle, spawn/remove/parent, Registry* и неизвестный life явно отклоняют поток с отключением клиента; повторный вход нужен для нового снимка. Чужая экипировка, выстрелы, анимации и навигационные поля не добавлены. Snapshot atomic=0 и common_world=0 остаются: вход после первого диапазона не объявляет полностью синхронизированный мир. Суффикс во время выдачи персонажа сохраняется и передаётся после InMap.

## Карта зависимостей

coop_session.cpp хранит JournalWindowReceiver и SelectedWindowReplay; after следующего диапазона проверяется против накопленного applied. coop_world.cpp добавляет JournalWindowCursor поверх текущего authority_journal и узкий coop_world_apply_selected_plan. Старые CJR1 helpers остаются для прежних native-тестов, но session их больше не вызывает. journal_end освобождает оба вида курсора до сброса журнала; temporary-file cleanup не снимает активный cursor.

После initial scalar/pose readback CSB2 передаётся replay.begin. Каждый window сначала проходит CRC, checkpoint/after/head и planner; writer проверяет все scalar/physics targets, записывает и считывает их. Только успех продвигает накопленные строки/applied и позволяет ACK. При частичной runtime-ошибке мир выгружается; rollback не обещан. Disconnect/leave чистят receiver, replay и host cursor; одиночные пути не включают этот поток.

## Провод

HELLO protocol14; protocol13 отвергается до bootstrap. TAIL_BEGIN=25 теперь 24 bytes: after8/head8/total4/CRC4. CHUNK=26 и END=27 сохраняют рамку; содержимое CJR2 имеет полный исходный checkpoint и after. TAIL_APPLIED=29 теперь 48 bytes: checkpoint32/after8/head8. Старые длины/квитанция28 не допускают вход. Первое подтверждение вызывает WORLD_CONFIRMED; в InMap ACK только возвращает поток в готовность к следующему диапазону. Игровые pose/died/leave пакеты продолжают обслуживаться параллельно с фрагментами CJR2.

Логи: host `window captured ... after/head`, client `window applied ... live=1`, host `window ACK ... live=1`. Release печатает последний applied и текущую sequence, поэтому отставание не скрыто. Status добавляет window active/границы/phase.

## Проверки

B0: 101 группа PASS, реальный coop_session.cpp с Winsock и world-shim. Сохранились первые bootstrap/CRC/обрыв/повторный вход; добавлены live host два диапазона без отпускания cursor, live client uses→condition без возврата к исходному CSB2, stale BEGIN без повторного writer, live ACK wait и blocked send с таймаутом. Тест допуска обновлён: cursor обязан сохраниться в InMap и исчезнуть после завершения leave.

B1.2: 5284 checks PASS + два pose-budget сценария/source ordering. 35 новых проверок извлечённых настоящих window_begin/export/sent/ack/release/changed функций: wrong snapshot, запись между ACK, неизменный base, journal failure, потеря суффикса, повторная pin и очистка. Native physics fixture теперь вызывает настоящий coop_world_apply_selected_plan, а не копию его последовательности.

B1.1 regression PASS. Логи `.graphify-build/cjr2-b0.txt`, `cjr2-b12.txt`, `cjr2-b11.txt`, сборка `cjr2-build.txt`. Source backup `Backups/2026-11-20-025733-before-cjr2-session`.

## Игровая приёмка

Чистый Кордон, живая dog_weak создана до подключения, хост остаётся рядом. Клиент из главного меню. Проверить InMap/набор/реплики; 20–30 секунд движения собаки на хосте и обновление положения на клиенте, status обеих сторон. Движения могут быть ступенчатыми, а модель без полной анимации. Пока не убивать собаку и не переносить/создавать выбранные общие объекты во время потока. Затем leave/rejoin клиента, leave хоста; вне сессии чистый save/load. Сверить в логах несколько соседних after/head и ACK, неизменный snapshot, очистку курсора. Первый отказ исследовать по логу, не обходить проверку успехом.

Далее — результаты игровой проверки, затем поддержка жизненного цикла/parent/классификация событий и сглаживание представления. B1.2 остаётся открытым.

## Установка

Полная сборка exit=0; после уточнения host status выполнены повторные сборка exit=0 и B0 101 PASS. SHA256 во всех трёх копиях: `9463082669804F5DDB0C09A25C4D00F031385C6E6A30C28263ED4F068CDD2F0A`. Manifest `.graphify-build/b12-cjr2-installed.json`; предыдущие exe сохранены в `Backups/2026-11-20-030458-before-cjr2-install`. Protocol14 требует одинаковые exe у хоста и клиента. Скрипты не менялись. Игровой результат ещё не подтверждён.

## Игровая приёмка, 20 ноября 03:11

Пользователь подтвердил сценарий и повторение движения собаки на клиенте; движение дёрганное. Сглаживание не реализовано, этот результат не означает готовые анимации/плавное представление.

Архив `.graphify-build/b12-cjr2-acceptance`: host.log 556160 bytes, client.log 823792 bytes, manifest.json с SHA256, chains.json с результатами программной сверки.

- Snapshot1/base129: 775 captured = 775 applied = 775 ACK, из них 774 live-диапазона; финальный head1347 совпадает на обеих сторонах.
- Snapshot2/base1378: 37 captured = 37 applied = 37 ACK, из них 36 live-диапазонов; финальный head1500 совпадает.

Для каждого потока проверены постоянный исходный base, records=head-after, непрерывность соседних after/head и точное соответствие capture→apply→ACK. Пропусков или повторного применения не обнаружено. Release: applied1347/journal1348 и applied1500/journal1501, retained=1 — по одной ещё не отправленной записи на момент завершения сессии, не ложное подтверждение. Два welcome и две mirror-выгрузки; ошибок window rejected/timeout, unexpected CJR2, tail lost, restore failed, FATAL/SCRIPT ERROR/stack trace не найдено. Одиночный save/load и видимое движение подтверждены пользователем.

Подшаг принят. Дёрганность фиксируется как ограничение прямого применения поз с интервалом передачи 100 мс: нужна интерполяция представления, не включение независимого AI. В status клиента phase=AwaitCharacter при InMap — неточная подпись W_LOADED в world_phase_name, не повторный выбор персонажа; поправить при следующей runtime-сборке. B1.2 в целом не завершён: lifecycle/parent/классификация событий и дальнейшая приёмка остаются.
