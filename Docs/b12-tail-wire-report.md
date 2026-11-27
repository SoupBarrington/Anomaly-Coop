# B1.2 — CJR1 в сетевой сессии, protocol=12

20 ноября, 01:57. Передача диапазона журнала подключена после начальной загрузки мира. Игровая приёмка подтверждена пользователем и логами 20 ноября, 02:02. common_world=0/atomic=0/full_applied=0: байты журнала ещё не применяются к объектам.

## Протокол

Protocol=12 несовместим с 11; старый peer отклоняется при Hello. WORLD_LOADED теперь содержит checkpoint 32 bytes: Scope16, snapshot_id u64, base_sequence u64. Хост принимает только checkpoint активного bootstrap cursor, сверяет Scope соединения и копирует ограниченный диапазон до текущего head. Export не меняет sent/applied курсора.

Добавлены сообщения: TAIL_BEGIN=25 (head u64, byte size u32, CRC u32; 16 bytes); TAIL_CHUNK=26 (offset u32 + до 4096 bytes); TAIL_END=27 (пустой); TAIL_RECEIVED=28 (checkpoint32 + head u64, 40 bytes). В одном тике отправляется до 16 фрагментов, с прежней ограниченной очередью/backpressure. Клиент проверяет CJR1 относительно полученного bundle, CRC/полноту/непрерывность и равенство header head объявленному head. До успешного finish нет квитанции.

Хост сверяет checkpoint/head квитанции, только затем отправляет WORLD_CONFIRMED и разрешает прежнее применение личного персонажа. Преждевременный WORLD_CONFIRMED клиент отвергает. Квитанция означает RECEIVED, не APPLIED: Journal::sent/acknowledge не вызываются, MirrorReady не объявляется. Курсор остаётся под проверкой потери хвоста до прежнего диагностического InMap и снимается replayed=0.

После получения клиент хранит decoded range и receiver до reset/leave; отмена/ошибка очищает buffers/checkpoint/head. TAIL_SENDING/TAIL_RECEIVING/TAIL_WAIT_RECEIVED используют heartbeat и прежние ограниченные таймауты. Загрузка собственного уровня не отменяет ожидаемую фазу ReceivingTail.

Логи: host `coop tail captured snapshot/base/head/records/bytes applied=0`, client `coop tail received ... verified=1 applied=0`, host `tail receipt verified head=... applied=0`. Верхняя граница фиксируется при WORLD_LOADED; записи, появившиеся ПОСЛЕ этого head до InMap, в текущий диапазон не входят. Для настоящего catch-up нужны дальнейшие диапазоны, применение и ACK. Внутренние Registry/SelectedReady payload пока остаются непрозрачными данными, не выполняются как Spawn/Destroy.

## Проверки

B1.2 3283 checks PASS + два сценария бюджета/source ordering. Добавлены три проверки извлечённого production export_tail с настоящим Journal, CJR1 decode и отказом чужого snapshot. Кодек checkpoint используется реальными session-тестами.

B0 95 групп PASS (actual coop_session.cpp, Winsock, engine shim). Обновлены полные menu bootstrap/character rejoin. Fake host→client проверяет фрагменты и точный повтор; actual host→fake client передаёт запись с payload 9000 bytes в нескольких сетевых фрагментах. Проверены CRC, чужой snapshot, пропущенный offset, неправильный head, ранний WORLD_CONFIRMED, неправильная квитанция и отказ protocol11. После ошибок очищаются загруженный мир, receiver и записи, персонаж не допускается. Runtime journal export в B0 заменён shim; настоящий export проверен B1.2.

B1.1 PASS. Полная сборка exit=0. Логи `.graphify-build/tail-wire-{tests,b0,b11,build}.txt`.

## Установка

Установлено в Game, Game copy, Game copy 2. SHA256 exe: `D2843781EDD585911D53161673EE2A0DB8716F7ED3D0E9CB136B24751DCB96EF`.
Source backup `Backups/2026-11-20-015215-before-tail-wire`; exe backup `Backups/2026-11-20-015707-before-tail-wire-install`; manifest `.graphify-build/b12-tail-wire-installed.json`.

## Приёмка и следующий шаг

Чистый Кордон/host рядом с dog_weak; клиент из меню, набор/InMap/status, leave/rejoin, leave хоста; вне сессии save/load. Проверить два checkpoint и совпадение head/records captured/received, verified=1/applied=0 и сохранность курсора. Нулевой диапазон допустим, если после capture журнал не изменился.

Далее — интерпретация записей выбранных объектов, применение в порядке sequence и настоящий applied ACK; получение CJR1 не завершает B1.2.2 и не доказывает согласованность всех native/Lua callbacks. До этого NPC клиента по-прежнему не повторяют движение хоста.


## Приёмка 20 ноября, 02:02

Пользователь подтвердил полный прогон. Логи host/client: 416579/552615 bytes, LastWriteTime 02:02:41/02:02:42; копии и SHA256 в `.graphify-build/b12-tail-wire-acceptance/`.

Первый диапазон: snapshot=1/base=61/head=207/records=146/bytes=10560. Второй: snapshot=2/base=443/head=515/records=72/bytes=5232. Host captured и client received совпали; оба client verified=1/applied=0, host receipt verified соответствует head. Это настоящая доставка нескольких сетевых фрагментов, а не только пустого диапазона.

Оба bootstrap cursor released retained=1/replayed=0. Head при release стал соответственно 208 и 516: по одной записи после фиксированной границы диапазона не передано. Это ожидаемый предел текущего транспорта; до настоящего MirrorReady необходимы дальнейший диапазон/согласованная граница и ACK применения.

Оба host boundary accepted=1/unchanged=1; CSB2 dogs=1/medkits=3,396 bytes. Scalar/pose verified=1; bindings observed=expected 26475 и 26427, complete=1; materialization online=planned=1503/applied=1. Подтверждены два welcome и две выгрузки mirror. Tail lost/restore failed/unexpected world/FATAL/SCRIPT ERROR/stack trace/Lua error/connect failed не обнаружены. Одиночный save/load подтверждён пользователем.

Подшаг принят. Далее интерпретация и применение выбранных записей с sequence, настоящий applied ACK и обработка хвоста после зафиксированного head. Сохранённые диапазоны пока не изменяют клиентский мир. B1.2.2 остаётся открыт; транспорт сам по себе не доказывает atomic cut.
