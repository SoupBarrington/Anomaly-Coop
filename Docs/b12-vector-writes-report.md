# B1.2.2 — записи Lua-векторов во время capture

18 ноября 2026. Protocol=10/common_world=0/atomic=0. Игровая приёмка пройдена совместно с packet readers.

## Реализация

Добавлена script_capture_write_policy: postcall luabind уведомляет capture по адресу объекта после успешной записи. Для auto_set self берётся с позиции 1 стека напрямую: его index_map устроен иначе, чем карта аргументов методов. Оригинальные getters, converters, return_reference_to и присваивания сохранены. Вне XRGAME_EXPORTS наблюдатель пустой; при неактивном capture преобразование Lua-объекта даже не выполняется.

Наблюдение подключено к x/y/z Fvector, всем активным изменяющим методам Fvector с return_reference_to, двум статическим generate_orthonormal_basis и присваиваниям CSE_Abstract.position/angle. Обычный basis наблюдает только up/right; normalized также dir. Читающие методы не помечены. Vector2/Vector4 не изменены.

Адрес сопоставляется только с текущим серверным объектом выбранной строки, его o_Position/o_Angle или четырьмя векторами текущего runtime XFORM (i/j/k/c). Runtime дополнительно должен совпадать с указателем исходной строки. Отсутствующий объект, временный вектор и неподходящий адрес игнорируются. Сопоставленный вход вызывает уже принятый state_write: отказ снимка sticky, счётчик насыщается, действие не блокируется. Нового события журнала/разрешения клиенту/сетевого импорта нет.

## Уточнение предыдущего аудита

Реальный Lua/luabind-стенд показал: def_readwrite для value-типа position возвращает копию. Сам по себе local p=se.position; p.x=... НЕ меняет se.position. Предыдущий отчёт о condition слишком широко называл это изменяемой ссылкой. Подтверждены отдельно копирование property, присваивание всей property и настоящие ссылки через pointer-return. Ссылки, полученные до capture, остаются действительными и отслеживаются по адресу при записи. Getter не заменён и не помечается как запись.

## Проверки и границы

Docs/test-b12.ps1: 881 PASS (193 journal +147 checkpoint +257 native capture +248 baseline +20 boundary +16 callback faults), два сценария бюджета поз. Добавлены тесты server position ABA, angle/whole-server address, четырёх runtime-векторов, временного/постороннего/null адреса, смены runtime, удаления registry и выключенного capture. Реальные capture-функции извлечены из cpp; геометрия native fixture упрощена.

Docs/test-b12-vector-lua.ps1: 14 сценариев PASS на настоящих собранных lua51.lib/luabind.lib и настоящем policy header. Геометрический класс стенда минимальный: проверяются bindings, а не математика Fvector. Подтверждены сохранённая до capture ссылка, scalar ABA, overload/chaining identity, копия property без ложной отметки, whole-property, static outputs и отключённое наблюдение. Полная сборка компилирует настоящие Fvector exports. Docs/test-b11.ps1: PASS.

Postcall видит успешно завершённый вызов; универсального перехвата native записей, всех функций с Fvector output и ошибок внутри вызова нет. Не охвачены записи через другие API, матрицу целиком, torso, STATE_Read/UPDATE_Read. Capture field comparison остаётся дополнительной защитой, но не доказательством атомарности. Следующий аудит — packet readers и прочие серверные export-входы выбранных объектов, затем согласованность native/scoc/runtime. B1.2.2 открыт.

Источник до правок: Backups/2026-11-18-202002-before-vector-writes. Новый файл: Engine/xray-monolith/src/xrServerEntities/script_capture_write.h. Полная сборка exit=0, лог .graphify-build/b12-vector-writes-build.txt.

Установлено во все три копии: SHA256=1D37377257ADDC0ADA0ABFB2AC12BEE7D97FC5DF5010B34D5423DE56CE5BFA4E, bytes=26842624. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-18-203625-before-vector-writes-install. Manifest: .graphify-build/b12-vector-writes-installed.json.

## Совместная приёмка 19 ноября, 21:22

Пользователь подтвердил полный запрошенный прогон объединённой сборки (векторы + packet readers). Логи Game: 21:22:36, 415627 bytes; Game copy: 21:22:37, 551812 bytes. Два successful welcome, два применения materialization и две выгрузки клиента. Оба снимка boundary unchanged=1/baseline_valid=1/accepted=1/atomic=0; CSB2 dogs=0/medkits=3, 307 bytes.

Status первой попытки хоста: callbacks failures=0, writes attempts=0, fields objects=3/checks=1165/reads=3495/failed=0; journal active=1/sequence=0/failed=0/save_rejected=0. Для второй попытки отдельный status со счётчиками не выведен, но её boundary accepted=1. Клиент: records=observed=26336/complete=1/common=live=1538/unavailable=0; materialization applied=1/failed=0/unresolved=0. Два плана online=planned: 1514 и 1513. FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/connect failed в проверенных логах не найдены.

Одиночный save/load/переход и управление подтверждены пользователем. Собак в baseline нет; этот прогон не подтверждает выполнение hooks на собаке. Специальные записи внутри callback проверены native/Lua-стендами, в игре их намеренно не вызывали. Оба подшага приняты; B1.2.2 открыт, atomic=0 сохраняется.