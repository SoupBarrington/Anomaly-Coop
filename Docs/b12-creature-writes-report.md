# B1.2.2 — Lua-записи серверного существа

19 ноября 2026. Protocol=10/common_world=0/atomic=0. Игровая приёмка пройдена.

## Реализация

Существующий script_capture_write policy подключён к CSE_ALifeCreatureAbstract team/squad/group, CSE_ALifeMonsterAbstract m_smart_terrain_id, clear_smart_terrain, smart_terrain_task_activate/deactivate и двум overload-setters travel_speed/current_level_travel_speed. Getter-overloads оставлены без наблюдения. Все setters сохраняют прежние действия и значения; hook после успешного вызова отмечает снимок непригодным при записи выбранного объекта, не запрещая действие и не создавая сетевой State.

SRotation yaw/pitch получили тот же postcall policy. Адресное разрешение capture теперь распознаёт o_torso текущего зарегистрированного CSE_ALifeCreatureAbstract. Сам o_torso() getter остаётся прежним и не отмечает чтение. В отличие от value property position, этот API действительно возвращает указатель: сохранённый до capture alias продолжает ссылаться на исходный поворот. Отдельные rotation и torso постороннего объекта не дают ложного отказа. Удалённый из registry объект не сопоставляется; dereference переданного произвольного адреса не выполняется.

Наблюдение действует только при capture_fields_active/capture_registry и для исходного выбранного списка. Scope/common-world/import/mirror permissions не менялись. Учитываются также поля, не входящие в CSB2: потенциальная запись callback способна менять нативное сохранение, поэтому снимок отклоняется консервативно, даже при восстановленном значении или неизменном журнале. Наблюдение не означает, что эти поля уже синхронизируются.

## Проверки

Docs/test-b12.ps1: 888 PASS (193 journal +147 checkpoint +264 native capture +248 baseline +20 boundary +16 callback faults), два сценария бюджета поз. Настоящая функция разрешения адреса извлекается из cpp; проверены torso ABA при неизменной sequence, посторонний указатель, удаление registry и неактивная фаза.

Docs/test-b12-vector-lua.ps1: 30 сценариев PASS на настоящем Lua/luabind (14 vector +6 packet +10 creature). Минимальный Creature fixture проверяет inherited base conversion, scalar fields, overloaded getter/setter, сохранённый указатель torso, yaw/pitch ABA, temporary rotation, другой объект и выключенный capture. Геометрия/ALife fixture упрощены; реальные сигнатуры компилируются полной сборкой. Скрипт также проверяет наличие policies в настоящих exports. Docs/test-b11.ps1: PASS.

Бэкап до правок: Backups/2026-11-19-212512-before-creature-writes. Логи: .graphify-build/b12-creature-writes-tests.txt, b12-creature-lua-tests.txt, b12-creature-writes-b11.txt, b12-creature-writes-build.txt.

## Граница

Это наблюдение Lua-входов после успешного вызова, не универсальный перехват native мутаций/исключений. Не закрыты visual/upgrade, brain/movement API, общая relation registry и другие состояния вне выбранного списка. Далее аудит visual/upgrade и оставшихся зависимостей native/scoc/runtime; B1.2.2 остаётся открытым, atomic=0.

Полная сборка exit=0. Установлено во все три копии: SHA256=BF7F5366CB6703B393F84FC28531E3C07EBA5D77955CEB8A102A64AF7AD1D373, bytes=26863616. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-19-212728-before-creature-writes-install. Manifest: .graphify-build/b12-creature-writes-installed.json.

## Приёмка 19 ноября, 21:31

Пользователь подтвердил полный запрошенный прогон. Логи Game и Game copy от 21:31:35, 523947 и 553979 bytes соответственно: два welcome и две выгрузки клиента, оба снимка boundary unchanged=1/baseline_valid=1/accepted=1/atomic=0. Первый CSB2 содержит dogs=1/medkits=3/dead_dogs=0 (396 bytes), второй dogs=2/medkits=3/dead_dogs=1 (485 bytes). Таким образом выбранная секция dog_weak действительно присутствовала, в повторном снимке есть и завершённая смерть.

Status первой попытки хоста: callbacks failures=0, writes attempts=0, fields objects=4/checks=1164/reads=4656/failed=0; journal active=1/sequence=415/failed=0/save_rejected=0. Отдельных status-счётчиков второй попытки нет; её принятие подтверждается boundary. Клиент: bindings records=observed=26473/complete=1/common=live=1532/unavailable=0; materialization applied=1/failed=0/unresolved=0. Два применения плана online=planned: 1509 и 1513. FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/connect failed в проверенных логах не найдены.

Управление, поведение собаки на хосте и одиночные save/load/переход подтверждены пользователем. Нулевой writes счётчик означает отсутствие наблюдаемых записей во время этого capture; искусственные записи проверены native/Lua-стендами. Подшаг принят, B1.2.2 открыт. Далее visual/upgrade и оставшиеся зависимости native/scoc/runtime; atomic=0 сохраняется.