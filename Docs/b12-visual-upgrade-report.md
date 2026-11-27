# B1.2.2 — Lua visual/upgrade серверного объекта

19 ноября 2026. Protocol=10/common_world=0/atomic=0. Игровая приёмка пройдена.

## Реализация

К исходному CSE_ALifeInventoryItem::add_upgrade и helper set_visual_name добавлен script_capture_write policy. Прежние сигнатуры/конвертеры/проверка пустого visual сохранены, unused add_upgrade_script не подменяет исходный экспорт. Адресное разрешение capture дополнено текущими inventory subobject (smart_cast) и visual() выбранной зарегистрированной строки. Это необходимо при множественном наследовании: адрес части объекта может отличаться от адреса сервера.

Успешно вернувшийся вызов во время capture выбранной жизни помечает снимок непригодным. Изменение мира продолжается, rollback и новый journal State не создаются. Setter того же значения и helper, вернувшийся после пустого имени visual, консервативно отмечаются. Getter/has_upgrade не изменены. Вне capture, для постороннего объекта или удалённого registry-entry отказ не возникает. Не-game policy остаётся пустым.

## Проверки

Docs/test-b12.ps1: 899 PASS (193 journal +147 checkpoint +275 native capture +248 baseline +20 boundary +16 callback faults), два сценария бюджета поз. Реальное адресное разрешение проверено на visual/inventory, стороннем адресе, удалении registry и выключенном capture. Native fixture упрощает layout; реальные смещения проверены отдельно.

Docs/test-b12-vector-lua.ps1: 39 сценариев PASS (14 vector +6 packet +10 creature +9 mixin). Настоящие lua51/luabind/policy, минимальный fixture с двумя смещёнными полиморфными базами: offset проверяется явно. Проверены обычные вызовы через производный объект, отдельные указатели на visual/inventory, getters, visual ABA, повторный upgrade, пустое имя, посторонний объект и выключенное наблюдение. Тест проверяет также наличие policy в настоящих exports. Docs/test-b11.ps1: PASS. Полная сборка exit=0.

Во время разработки стенда отдельная форма visual_type.set_visual_name(mixed,...) / inventory_type.add_upgrade(mixed,...) завершилась pure virtual function called. Повтор с active=false дал тот же результат (новый observer возвращается до conversion). Сбой воспроизведён в минимальном стенде; перенос на игровую иерархию не доказан. Эта форма вызова не заявляется как прошедшая проверка и не исправлялась данным подшагом. Обычные вызовы mixed:method и base_pointer:method проходят. Синхронизация апгрейдов/смены экипировки другого игрока по-прежнему не реализована этим наблюдением.

Бэкап исходников: Backups/2026-11-19-213319-before-visual-upgrade. Логи .graphify-build/b12-visual-upgrade-tests.txt, b12-visual-upgrade-lua.txt, b12-visual-upgrade-b11.txt, b12-visual-upgrade-build.txt.

## Следующий шаг

Свести покрытые Lua-входы и оставшиеся native/scoc/runtime зависимости в конечный перечень требований согласованного cut; не объявлять atomic=1 по одним нулевым счётчикам. Brain/movement, relation registry и неподдержанные объекты пока не покрыты универсальным наблюдением. B1.2.2 открыт.

Установлено во все три копии: SHA256=9E69E7051D0CBDB990629E0AC377C7009EDD63753441D536ECECA1ADDB980C73, bytes=26865152. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-19-213600-before-visual-upgrade-install. Manifest: .graphify-build/b12-visual-upgrade-installed.json.

## Приёмка 19 ноября, 21:39

Пользователь подтвердил полный прогон. Логи Game и Game copy от 21:39:17, 418266 и 554942 bytes: два welcome и две выгрузки клиента. Оба снимка boundary unchanged=1/baseline_valid=1/accepted=1/atomic=0; CSB2 dogs=0/medkits=3/dead_dogs=0, 307 bytes.

Status первой попытки хоста: callbacks failures=0, writes attempts=0, fields objects=3/checks=1167/reads=3501/failed=0; journal active=1/sequence=0/failed=0/save_rejected=0. Отдельных status-счётчиков второй попытки нет, её принятие подтверждается boundary. Клиент: bindings records=observed=26342/complete=1/common=live=1546/unavailable=0; materialization applied=1/failed=0/unresolved=0. Два применения плана online=planned: 1522 и 1526. FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/connect failed в проверенных логах не найдены.

Модели, управление, смена личной экипировки и одиночные save/load/переход подтверждены пользователем. Нулевой writes означает отсутствие наблюдаемых записей во время capture; искусственные вызовы visual/upgrade проверены стендом, в игре не провоцировались. Подшаг принят, B1.2.2 открыт. Далее сводный аудит границы native/scoc/runtime; atomic=0 сохраняется.