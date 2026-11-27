# B1.2.2 — Lua-вызовы серверных packet readers

19 ноября 2026. Protocol=10/common_world=0/atomic=0. Совместная игровая приёмка с Lua-векторами пройдена. Пользователь сообщил, что сборку векторов от 18 ноября 20:36 ещё не проверял; доступные логи 20:17 относятся к принятой предыдущей сборке condition.

## Изменение

В XRGAME_EXPORTS ветке luabind_virtual_abstract экспорт STATE_Read получил script_capture_write<CSE_Abstract>. Такой же policy добавлен к STATE_Read и UPDATE_Read базового CSE_Abstract. Сохранены исходные native virtual function и wrapper default. Это postcall только Lua-bound вызова: C++ загрузка мира напрямую через STATE_Read/UPDATE_Read не помечается. STATE_Write/UPDATE_Write не изменены. Не-game ветка общего макроса оставлена прежней, policy в базовом экспорте вне XRGAME_EXPORTS пустой.

При успешном Lua-read выбранного зарегистрированного объекта во время capture адрес приводит к существующему sticky отказу снимка. Действие продолжает выполняться, отмены/rollback/нового State нет. Даже чтение пакета того же состояния консервативно отмечается как запись. Нормальные вызовы вне capture, чтение в посторонний объект и запись состояния в выходной пакет не отмечаются.

## Проверки

Docs/test-b12.ps1: 881 PASS + два сценария бюджета поз. Docs/test-b11.ps1: PASS. Docs/test-b12-vector-lua.ps1: 14 vector + 6 packet сценариев на настоящем lua51/luabind и policy header. Packet fixture минимальный, не настоящий NET_Packet: проверяются virtual/default binding, reader ABA, вызов через класс, writer без отметки, другой объект и выключенный capture. Скрипт дополнительно проверяет наличие policy в обоих базовых экспортах и общем макросе; настоящие серверные сигнатуры проверяет полная сборка.

Логи: .graphify-build/b12-packet-read-tests.txt, b12-packet-read-b11.txt, b12-packet-lua-tests.txt, b12-packet-read-build.txt. Бэкап исходников: Backups/2026-11-19-211422-before-packet-read-capture.

## Ограничения и продолжение

Postcall не является перехватом всех native записей и не покрывает незавершённый вызов при исключении. Поля unsupported объектов и Lua-override, который не вызывает native экспорт, автоматически не становятся покрытыми. Сохраняются field checks, callback failure и журнал, но atomic=1 не заявляется. B1.2.2 открыт. Далее аудит прочих изменяемых CSE exports (torso, team/squad/group, upgrade/visual) и проверка согласованности runtime/native/scoc. До следующего изменения exe — совместная игровая приёмка векторов и readers.

Полная сборка exit=0. Установлено во все три копии: SHA256=1042508CC6C7382E7491126B643D4D2F8A7E5CF947451479CCC86B6E1A394201, bytes=26861056. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-19-211630-before-packet-read-install. Manifest: .graphify-build/b12-packet-read-installed.json.

## Совместная приёмка 19 ноября, 21:22

Пользователь подтвердил полный запрошенный прогон объединённой сборки (векторы + packet readers). Логи Game: 21:22:36, 415627 bytes; Game copy: 21:22:37, 551812 bytes. Два successful welcome, два применения materialization и две выгрузки клиента. Оба снимка boundary unchanged=1/baseline_valid=1/accepted=1/atomic=0; CSB2 dogs=0/medkits=3, 307 bytes.

Status первой попытки хоста: callbacks failures=0, writes attempts=0, fields objects=3/checks=1165/reads=3495/failed=0; journal active=1/sequence=0/failed=0/save_rejected=0. Для второй попытки отдельный status со счётчиками не выведен, но её boundary accepted=1. Клиент: records=observed=26336/complete=1/common=live=1538/unavailable=0; materialization applied=1/failed=0/unresolved=0. Два плана online=planned: 1514 и 1513. FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/connect failed в проверенных логах не найдены.

Одиночный save/load/переход и управление подтверждены пользователем. Собак в baseline нет; этот прогон не подтверждает выполнение hooks на собаке. Специальные записи внутри callback проверены native/Lua-стендами, в игре их намеренно не вызывали. Оба подшага приняты; B1.2.2 открыт, atomic=0 сохраняется.