# B1.2.2 — передача CWB1/CSB2, protocol 11

19 ноября 2026. Новый протокол передаёт и проверяет четыре части снимка. common_world=0/atomic=0, applied=0. Игровая приёмка пройдена.

## Wire

Hello/Welcome используют protocol=11; предыдущие версии отвергаются до world transfer. Frame header прежний. WORLD_BEGIN теперь содержит ровно CWB1 (114 bytes) вместо Scope+трёхфайлового manifest. Scope включён в checkpoint CWB1 и должен совпасть с уже согласованным Scope соединения.

WORLD_CHUNK сохраняет формат index u8, offset u32 LE, payload 1..4096 bytes. Индексы строго последовательно: 0 scop, 1 scoc, 2 COI2, 3 CSB2. Три первые части принимает прежний Pair, затем BundleReceiver собирает CSB2 с точным offset/объявленным размером. Четвёртая часть ограничена форматом CSB2 (40+65535*89 bytes). WORLD_END по-прежнему пустой; требуется полный комплект, CRC/размеры, одинаковый checkpoint и точный каталог выбранных lives/sections/parents. Только затем выполняется coop_world_install и отправляется WORLD_LOADING. Структурная проверка и native decompression установщика сохранены.

Повтор BEGIN, неверный порядок/offset, лишние/недостающие bytes, повреждение, чужой Scope и повтор END отклоняются. После первой ошибки receiver не возобновляется без clear; session закрывает текущую попытку. Обрыв/leave/reset_world очищает Pair, receiver и host send baseline. Транспорт TCP отделяет старое соединение; первая допустимая CWB1 текущего bootstrap назначает snapshot_id/base. Независимого nonce запроса или заранее согласованного snapshot_id пока нет. CRC не является аутентификацией недоверенного сервера.

## Хост и клиент

Хост делает существующий capture/seal, затем coop_world_export_bundle повторно проверяет Scope и соответствие Pair сохранённому manifest/CSB2 перед копированием в очередь передачи. WORLD_END отправляется после четвёртой части; большие файлы освобождаются после постановки END. Локальная host диагностика bundle сохранена.

Клиент хранит проверенный CSB2 и manifest в BundleReceiver до конца сессии; после установки освобождает три входных файла. Это ещё не импорт, ACK журнала или MirrorReady. Status: coop bundle_rx complete=1 snapshot/base/bytes applied=0. На хосте bundle_rx complete=0 нормально. Старая строка coop bundle относится к локальному capture и на клиенте остаётся valid=0. Вывод bundle received подтверждает проверку перед загрузкой. Неподвижный AI/неполные анимации и отсутствие обновления чужой экипировки этим этапом не меняются.

## Проверки

Docs/test-b12.ps1: 1513 checks PASS (899 прежних +614 bundle), два сценария бюджета поз. Добавлены последовательный receiver, преждевременный/повторный END/BEGIN, неверный index/offset/длина, CRC CSB2, отсутствие части, ошибка sticky, foreign Scope. Настоящий coop_world_export_bundle извлечён из cpp: mismatch Scope/Pair и неготовый capture не меняют выходные данные; успешный экспорт соответствует seal.

Docs/test-b0.ps1: 87 групп PASS. Стенд компилирует настоящий coop_session.cpp, использует реальные Winsock сокеты и подменяет границу движка. Обновлены fixtures и handshake для четвёртой части; проходят полный menu→load→character→replica, отказ protocol10, foreign scope, шесть bundle fault/abort сценариев с проверкой отсутствия install/start и очистки данных. Недостающие shim journal callbacks добавлены как no-op: журнал здесь не проверяется, его проверяет B1.2 suite.

Docs/test-b11.ps1 PASS. Полная сборка exit=0. Логи .graphify-build/b12-wire-tests.txt, b12-wire-b0.txt, b12-wire-b11.txt, b12-wire-build.txt. Source backup Backups/2026-11-19-224951-before-bundle-wire; новый header coop_bundle_transfer.h. Реальный host Lua/native capture проверяется отдельной игровой приёмкой.

## Следующее

Подтвердить приём настоящего CSB2 клиентом и смену snapshot при rejoin. Затем native/load roundtrip и точка начального применения выбранного состояния; подключение journal tail/catch-up и его удержания остаётся отдельным требованием. B1.2.2 не закрыт одной доставкой bytes. B075 (legacy join с уровня) остаётся open, для этого сценария вход только из главного меню.

Установлено во все три копии: SHA256=D234D0B6C83F8DD9505DDE0E6884016AF809E359C5586849F640DC6941B1DB57, bytes=26878464. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-19-225427-before-bundle-wire-install. Manifest: .graphify-build/b12-wire-installed.json.

## Приёмка 19 ноября, 22:57

Пользователь подтвердил полный прогон. Логи Game и Game copy от 22:57:28 (419016 и 556640 bytes). Host capture snapshot=1 и 2, base=0, bundle valid=1/bytes=114, boundary accepted=1/unchanged=1. Клиент оба раза получил verified=1/bytes=307/applied=0 с теми же snapshot/base; status после обоих входов bundle_rx complete=1. Два welcome и две выгрузки клиента.

Host status после обеих попыток: callbacks failures=0/writes attempts=0/fields objects=4/checks=1164/reads=4656/failed=0; journal failed=0/save_rejected=0. Client materialization оба раза online=planned=1490/applied=1/unresolved=0/failed=0. Bindings records=observed 26351, затем 26346; complete=1/common=live=1512/unavailable=0. Изменение количества записей между отдельными снимками допустимо; внутри каждого соответствие полное. Ошибок FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/connect failed не найдено. Одиночный save/load подтверждён пользователем.

Подшаг доставки принят. CSB2 получен и проверен, но не применён; B1.2.2 открыт. Следующая работа — сравнение восстановленного native/Lua состояния выбранных объектов с CSB2 и определение точки начального применения, затем удержание хвоста/catch-up. B075 legacy join с уровня остаётся open.