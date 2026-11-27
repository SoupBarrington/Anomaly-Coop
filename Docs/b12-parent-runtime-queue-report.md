21 ноября, 02:01: после client-only reconnect snapshot2/base0 выброс medkit life27251 применён, окна подтверждены до head11. Следующее окно after11/head13 отклонено: UnsupportedKind(error4), sequence12, ДРУГАЯ life27264. Host journal затем содержит sequence14 SelectedReady для life27264. Точный kind записи12 в текущем логе не напечатан; RegistryAdd/RegistryParent не различаем предположением. verify_shell/pose_readback отсутствуют, это другой отказ, не доказательство исправления предыдущего. Последующий snapshot3/base14 успешно загружен. Take после reconnect не выполнен; полная приёмка не закрыта. Архив `.graphify-build/b12-rejoin-lifecycle-failure/`. Повторять тот же ручной прогон до поддержки lifecycle малоинформативно. Следующий необходимый подшаг B1.2: обработка регистрации/готовности и удаления выбранных lives с binding/materialization и ACK только после применения, согласно существующему плану; неподдержанные события не пропускать. Ранее наблюдавшийся verify_shell остаётся отдельным открытым дефектом с установленной диагностикой. Exe/protocol16 не изменены.
21 ноября, 01:53: диагностический повтор прошёл. Общая medkit life27241: два составных переноса (4 Parent), затем drop (1 Parent), восемь live-окон до head13; все capture/apply/ACK совпадают, verify_shell/rejected отсутствуют. Client-only leave/join в непрерывную host-сессию теперь подтверждён: snapshot2/base13, начальные scalar/pose verified, набор выдан и welcome player3; затем штатный leave хоста. Drop/take ПОСЛЕ этого повторного входа не выполнялись. Архив `.graphify-build/b12-shell-readback-diag-acceptance/`, цепочки и hashes в chains.json. Диагностическая сборка B6F98BD1F8702C7661118D97E5B88001941B691B8271C4305A2E033DEE6B75BB, protocol16. Предыдущий verify_shell не воспроизведён, его причина и исправление не установлены; диагностика сохранена. Остаётся проверка переноса после reconnect, без повторения одиночной регрессии.
21 ноября, 01:31: новый отказ после drop общей medkit. Перенос и окна до head11 подтверждены, окно after11/head13 отвергнуто клиентом: initial_poses verify_shell, window WriterFailed. В журнале нет FATAL; наблюдается закрытие сессии после неуспешного readback физической оболочки. Это произошло до проверки client-only reconnect. Архив: `.graphify-build/b12-shell-readback-failure/`. Добавлена диагностика life, полной ожидаемой/фактической матрицы, максимальных ошибок basis/position и rigid-флагов. Допуски и поведение не изменены; причина расхождения пока не установлена, исправление не заявляется. Protocol=16. Требуется повторить drop на диагностической сборке и прочитать матрицы; приёмка составного переноса/reconnect остаётся открытой.
21 ноября, 01:27: повторная приёмка подтверждает восстановление navigation: life27447 graph378/378, node57415→60528, затем scalar/pose verified и успешный вход с выдачей набора/репликой. Восемь Parent (три составных переноса и drop/take) применены и подтверждены; capture/apply/ACK всех окон совпали. Архив `.graphify-build/b12-parent-rejoin-nav-acceptance/`. ВАЖНАЯ ГРАНИЦА: повторный вход в этих логах выполнен после leave→host на стороне хоста (новая сессия, snapshot1/base0), а не client-only reconnect в непрерывную сессию. Ошибки 10061 были пока хост не слушал; один transfer() вызван на клиенте без prepare и отклонён. Сам дефект navigation больше не воспроизвёлся. Для полного закрытия исходного сценария остаётся короткий leave/join только клиента при работающем хосте и один drop/take после возвращения. Остальной сценарий пользователь подтвердил словами «Всё прошло»; не подменяем этим отсутствующий лог непрерывной host-сессии.

21 ноября: [исправление reconnect после переноса](b12-parent-rejoin-nav-report.md). В прогоне 20 ноября составные переносы прошли, но snapshot2/3 отвергались из-за navigation привязанной medkit. Runtime теперь распознаёт только наследование навигации владельца и восстанавливает host graph/node с проверкой карты и readback. B1.2 6117 checks + 2 сценария PASS; protocol=16 прежний. Повторная игровая приёмка reconnect ожидается.

# B1.2 — составной parent-перенос: runtime completion

20 ноября 2026. Очередь подключена к игровым событиям; сборка и расширенный probe установлены во все три копии. Protocol=16 без изменений формата Parent/CJR2. Игровая приёмка ожидается.

## Изменение

Host server commit теперь помещает каждую смену владельца в ParentCommitQueue. Отдельные receipts позволяют наблюдать reject→take одной жизни без прежнего отказа по второму pending. Очередь и каталог инициализируются только после успешного снимка; незавершённые переходы препятствуют снимку, reset журнала очищает состояние.

CLevel::cl_Process_Event перед обычными GE_TRADE_SELL/BUY и GE_OWNERSHIP_REJECT/TAKE без изменения позиции чтения пакета получает receipt. После GO->OnEvent — включая Inventory::Take/Drop, on_after_take и скриптовые callbacks — завершает receipt. Нет нового исполнения ownership events, обхода guards или изменения single-player handlers. На mirror и вне host-журнала observer ничего не делает.

Перед обработчиком сверяются текущий runtime parent, ID/life, ожидаемый новый владелец и ближайший незавершённый receipt. После обработки заново разрешаются объект и жизнь; проверяются Scope, online, секция, runtime parent и его жизнь. Server ID_Parent проверяется против последнего committed parent очереди: он уже может содержать следующий owner. Полная запись использует runtime pose/navigation и uses/condition после этого обработчика, поэтому промежуточное root-состояние GE_TRADE_SELL сохраняется даже без root shell на хосте. Указатель на предмет через callback не удерживается.

Готовый префикс немедленно добавляется в журнал в commit-порядке. Parent-каталог обновляется из конкретного события, а не из уже изменённого server parent. Tick только контролирует тайм-аут/выпускает готовый префикс; опрос конечного H_Parent больше не подменяет событие. Pose sampling не публикует трансформ жизни с pending parent.

## Границы

Смена uses/condition той же medkit при незавершённом parent сейчас явно устанавливает journal_failed: такие записи нельзя незаметно переставить через ownership. Это консервативный отказ, а не полная поддержка мутирующих ownership callbacks. Удаление/замена жизни, несогласованное завершение, пропущенный обработчик и timeout также не подтверждаются как успешные события. Обработчики иных ownership-путей без обычного Level dispatch не считаются поддержанными автоматически.

Common↔Personal, новые/удалённые lives, расширение классов и анимации не реализованы этим изменением. Прямой transfer в одиночном мире работает штатным путём, observer неактивен.

## Проверки

B1.2 — 6108 checks PASS + два pose-budget сценария и source-order checks. B0 — 103 группы PASS, B1.1 PASS. Сборка DX11-AVX exit=0. LuaJIT проверил синтаксис расширенного probe.

Native host-тест извлекает настоящие prepare/commit/begin/finish/drain функции: оба server commits выполняются до первого runtime completion; server уже у B, runtime становится root с x=33, затем у B. Проверяются два полных payload и обновление каталога на каждом шаге. Также проверены runtime-parent mismatch, подмена жизни, запрет перестановки same-life condition и timeout без публикации выдуманной позы.

Новый native-тест CLevel::cl_Process_Event (34 проверки) проверяет все четыре типа ownership, сохранность packet cursor, ровно один native OnEvent, порядок completion после обработчика, короткий пакет, unknown/non-game target и обычное событие. Компонент очереди — 113 checks, включая read-only receipt matching и последний committed parent. Native-тесты клиентского writer/CJR2 replay продолжают проходить.

Логи `.graphify-build/parent-runtime-queue-{build,b12,b0,b11}.txt`. Source backup `Backups/2026-11-20-041712-before-parent-runtime-queue`. Manifest установки `.graphify-build/b12-parent-runtime-queue-installed.json`; SHA256 exe `C7F5FFD69CE26845692FE202EFB886E2A54AC33FDCDD652EC56F22AFE99BE18E`.

## Приёмка

До host на чистом Кордоне, рядом с двумя живыми NPC:
`run_string coop_parent_probe.prepare()`; закрыть консоль на 3–5 секунд. Скрипт выбирает двух NPC в пределах 40 м, печатает second_owner; если это nil, подойти к двум NPC и повторить подготовку ДО host. Создание недостающей medkit допускается только до подключения клиента.

Далее host и join клиента из главного меню до InMap. На хосте `run_string coop_parent_probe.transfer()`, закрыть консоль на 3–5 секунд, status обеих сторон. Повторить transfer() с такой же паузой — возврат первому NPC. Это штатный TransferItem, который отправляет SELL+BUY подряд; пауза только между отдельными полными переносами.

Затем обычные drop()/take() с паузами: аптечка должна появляться/исчезать в обеих копиях. Проверить leave/rejoin клиента, leave хоста; вне сессии — обычный подбор/выброс и чистый save/load. При первом сбое остановиться. По логам ожидаются два Parent на один transfer, завершённые receipts, точные capture/apply/ACK и отсутствие journal_failed. Сам факт успешной сборки не заменяет эту игровую приёмку.

После приёмки: продолжить жизненный цикл выбранных общих объектов (новые/удалённые lives), сохраняя явный отказ неподдержанных записей. B1.2 целиком остаётся открытым.
