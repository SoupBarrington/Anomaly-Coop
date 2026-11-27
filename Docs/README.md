**22 ноября 2026.** Завершён B1 для двух игроков на одной карте, protocol=69. Следующий этап по плану — B2. Результаты и сценарии регрессии собраны в [журнале B1](b1-progress.md).

21 ноября: [исправление reconnect после переноса](b12-parent-rejoin-nav-report.md). В прогоне 20 ноября составные переносы прошли, но snapshot2/3 отвергались из-за navigation привязанной medkit. Runtime теперь распознаёт только наследование навигации владельца и восстанавливает host graph/node с проверкой карты и readback. B1.2 6117 checks + 2 сценария PASS; protocol=16 прежний. Повторная игровая приёмка reconnect ожидается.

20 ноября: [составной перенос — очередь подключена к runtime](b12-parent-runtime-queue-report.md). Receipt перед Level OnEvent и полный захват после callbacks сохраняют reject→take, даже если server parent уже изменён второй раз. Сборка и probe.transfer() установлены в три копии; protocol=16 прежний. B1.2 6108 checks + 2 сценария, B0 103 группы, B1.1 PASS. Игровая приёмка между двумя NPC ожидается; same-life scalar callbacks во время pending, Common↔Personal и новые/удалённые lives остаются ограничениями.

20 ноября: [очередь завершения составного переноса](b12-parent-queue-report.md) готова отдельным компонентом. Сохраняет каждый server commit, промежуточную позу и порядок runtime-завершений; bounded pending/timeout, stale tickets и append failure проверены. 110 новых checks, полный B1.2 — 6058 PASS + 2 сценария. Exe/protocol=16 прежние. Далее подключение очереди к завершению игровых ownership handlers; составной перенос в игре пока не включён.

20 ноября, 04:10: [полный Parent для общей medkit](b12-parent-delivery-report.md) принят в сценарии отдельных drop/take, protocol=16. Видимость на открытой земле подтверждена пользователем; два Parent и все 8 live-окон совпали capture/apply/ACK до head11, ошибок нет. B1.2 остаётся открытым: составные host-переносы, новые/удалённые lives и дальнейшее расширение синхронизации.

20 ноября: исправлен [сбой parent-каталога после снимка](b12-parent-delivery-report.md). В первой игровой проверке клиент отклонял RegistryParent вместо полного события: временный capture_ids уже был очищен. Постоянный parent_catalog теперь живёт до конца сессии; regression с очисткой временной таблицы проходит. B1.2 5948 checks + 2 сценария, protocol=16 прежний; повторная игровая приёмка ожидается.

20 ноября: [полный Parent event и применение общей medkit](b12-parent-delivery-report.md), protocol=16. 94-байтное событие с previous/новым owner, состоянием, позой/nav; ordered CJR2 replay, узкий inventory/physics writer и readback до ACK. B1.2 5947 checks + 2 сценария, B0 103 группы, B1.1 PASS. Сборка установлена в три копии; игровая приёмка ожидается. Common↔Personal и несколько незавершённых host-parent commits одной жизни остаются ограничениями; optional probe для отдельных drop/take установлен.

20 ноября: [план смены владельца общей medkit](b12-parent-plan-report.md) готов отдельно от runtime. Проверяет текущий common catalog/жизни/owner capability/циклы; выброс требует авторитетную позу, личные домены явно отклоняются. 49 новых checks, B1.2 всего 5484 PASS + 2 сценария. Exe/protocol=15 прежние. Далее полный parent-переход с позой и ordered replay/runtime, без молчаливого ACK RegistryParent.

20 ноября, 03:29: [mirror death, protocol=15](b12-mirror-death-report.md) принят. В логе один переход смерти в after561/head566 и ещё 20 успешных диапазонов после него; всего 278 capture/apply/ACK совпали до head593, ошибок нет. Полный сценарий подтверждён пользователем; rejoin к трупу/solo save-load в доступных логах отдельно не представлены. Далее parent/новые lives/создание-удаление, сглаживание остаётся отдельно.

20 ноября, 03:21: [смерть dog_weak и локальный corpse shell, protocol=15](b12-mirror-death-report.md) подключены и установлены в три копии. Narrow mirror writer без штатных Die/Lua/отношений, preflight всех целей, physical readback до ACK. B1.2 5435 checks + 2 сценария, B0 102 группы, B1.1 PASS; сборка exit=0. Игровая приёмка ragdoll ожидается; полный loot/костная поза/создание новых lives ещё не поддержаны.

20 ноября: [план перехода dog_weak в смерть](b12-death-plan-report.md) готов в отдельном opt-in режиме. Одно действие на life, порядок sequence, at_death отдельно от финальной позы; конфликт временных отметок/незавершённая смерть отвергаются. 106 новых checks, B1.2 всего 5390 PASS + 2 сценария. Runtime остаётся StableOnly, exe/protocol=14 прежние. Далее узкий mirror death writer/физика без повторных world callbacks, затем сборка и игровая приёмка.

20 ноября, 03:11: [CJR2 в InMap, protocol=14](b12-cjr2-session-report.md) принят. Snapshot1/base129: 775 диапазонов до head1347; snapshot2/base1378: 37 до head1500. Capture/apply/ACK совпали, цепочки непрерывны, 810 live-диапазонов, ошибок нет. Пользователь видит повторение движения, но оно дёрганное: интерполяция ещё не реализована. Далее lifecycle/parent/классификация и представление; B1.2 остаётся открытым.

20 ноября, 03:04: [CJR2 подключён к bootstrap и InMap, protocol=14](b12-cjr2-session-report.md), установлен в три копии. Курсор сохраняется после входа, следующие диапазоны идут от applied ACK; bounded transfer/30-секундный timeout, накопленное состояние/readback. B0 101 группа PASS, B1.2 5284 checks + 2 сценария, B1.1 PASS, сборка exit=0. Игровая приёмка ожидается. Поддержаны State существующих dog_weak/medkit; lifecycle/parent/unknown life явно отклоняются, анимации/B2 не включены.

20 ноября: [приём CJR2 и накопленное применение](b12-window-replay-report.md) готовы отдельно от session. Каждый диапазон продолжает подтверждённые строки прошлого head; повтор/пропуск отвергаются до writer, ошибка readback не двигает applied. Новый стенд 898 checks + 12 native bridge, B1.2 всего 5249 PASS + 2 сценария. Exe/protocol=13 прежние; далее подключение CJR2 к session/runtime и игровой прогон после новой сборки.

20 ноября: [CJR2 и курсор последовательных диапазонов](b12-journal-window-report.md) готовы отдельно от runtime. Исходный checkpoint сохраняется, after/head отделены от base; новый диапазон разрешён после точного sent→applied ACK. 429 новых проверок, B1.2 всего 4339 PASS + 2 сценария. Exe/protocol=13 прежние, игровая проверка не нужна. Далее приём/накопленное состояние planner и подключение к session; непрерывная передача пока не включена.

20 ноября, 02:44: [первый хвост и applied ACK, protocol=13](b12-tail-apply-report.md) приняты. Два входа: snapshot1/base128/head266/138 записей и snapshot2/base792/head865/73 записи совпали у host capture, client applied и host ACK; changed=1, verified=1. При release осталась ещё одна запись после каждого head (267/866): непрерывная догонка — следующий подшаг. Ошибок применения/входа нет; одиночный save/load подтверждён пользователем. B1.2.2 открыт.

20 ноября: [применение первого хвоста, protocol=13](b12-tail-apply-report.md) подключено к runtime. Сначала полный preflight selected/scalars/physics, затем запись/readback и отдельный applied ACK; хост двигает sent/applied курсор. Native B1.2 3910 checks PASS + 2 сценария, B0 98 групп PASS, B1.1 PASS; полная сборка exit=0. Установлено в три копии в 02:19, игровая приёмка ожидается. Передаётся один фиксированный диапазон; дальнейший suffix/lifecycle и непрерывная синхронизация ещё не готовы, B1.2.2 открыт.

20 ноября: [план применения selected State-записей](b12-selected-replay-report.md) готов отдельно от runtime: позы/health/uses/condition/death clocks, строгие sequence и проверка всего диапазона; неподдержанные lifecycle/registry/unknown-life отклоняются без частичного результата. 574 новых checks + 2 native writer→planner, B1.2 всего 3859 PASS + 2 сценария. Exe/protocol=12 прежние, игровая проверка не нужна. Далее runtime-применение и applied ACK; B1.2.2 открыт.

20 ноября, 02:02: [доставка CJR1, protocol=12](b12-tail-wire-report.md) принята. Host/client совпали: snapshot1/base61/head207/146 записей и snapshot2/base443/head515/72 записи, verified=1/applied=0. Квитанции подтверждены, retained=1; после каждого head ещё одна запись осталась за диапазоном. Два входа/выгрузки без ошибок. Далее применение и applied ACK/дальнейшая догонка; B1.2.2 открыт.

20 ноября, 01:57: [CJR1 подключён к сессии, protocol=12](b12-tail-wire-report.md), установлен в три копии. После WORLD_LOADED передаются head/диапазон/CRC, клиент возвращает квитанцию received (не applied), затем продолжает вход. B1.2 3283 checks + 2 сценария, B0 95 групп, B1.1 PASS; сборка exit=0. Приёмка ожидается, replay/common_world пока выключены; B1.2.2 открыт.

20 ноября: [CJR1 и приёмник хвоста](b12-journal-transfer-report.md) реализованы отдельно: точный checkpoint/base/head, непрерывные sequence, ограниченные фрагменты/CRC, terminal failure, без sent/applied ACK. 1561 новых checks; B1.2 всего 3280 PASS + 2 сценария. Session/exe/protocol=11 прежние, игровой прогон не нужен. Далее подключение транспорта CJR1; B1.2.2 открыт.

20 ноября, 01:43: [курсор bootstrap-журнала](b12-bootstrap-tail-report.md) принят. Snapshot/base 1/163→head304 и 2/677→head755: retained=1/replayed=0, соответственно 141 и 78 записей после снимка. Оба входа/выгрузки успешны, scalar/pose/bindings/materialization полные, ошибок нет. Далее интеграционная сверка и доставка хвоста; B1.2.2 открыт, common_world=0.

20 ноября, 01:40: [курсор журнала во время bootstrap](b12-bootstrap-tail-report.md) установлен в три копии. Точный snapshot/base закрепляется до WORLD_BEGIN, потеря хвоста прерывает вход; отмена/завершение снимают курсор без ACK (replayed=0). B1.2 1719 checks + 2 сценария, B0 92 группы, B1.1 PASS; сборка exit=0. Приёмка ожидается, protocol=11/common_world=0, B1.2.2 открыт.

20 ноября, 01:34: [начальное здоровье](b12-initial-health-report.md) принято. Оба входа с раненой dog_weak health=0.248191 и мёртвой: scalar/pose verified=1, health_restored=0 (native load уже совпал), bindings/materialization полные, два welcome/unload, ошибок нет. Далее согласованность checkpoint и удержание хвоста журнала; B1.2.2 открыт.

20 ноября, 01:26: [начальное здоровье dog_weak](b12-initial-health-report.md) установлено в три копии. Health восстанавливается в runtime/server только внутри совпадающего состояния жизни; смена dead и transient health<=0/dead=0 отклоняются до записи, проверен killer invariant. B1.2 1679 checks + 2 сценария, B0 89 групп, B1.1 PASS; сборка exit=0. Приёмка ожидается. Protocol=11/full_applied=0, B1.2.2 открыт.

20 ноября, 01:17: [начальные позы](b12-initial-poses-report.md) приняты. Четыре входа; последние два подтверждают roots=3/characters=1/shells=2/verified=1 (живая dog_weak, труп, корневая medkit). Scalar/bindings/materialization успешны, четыре welcome/unload, ошибок нет. Далее поддерживаемость selected health/dead и согласованность checkpoint; полный ragdoll/поток движения/хвост журнала впереди, B1.2.2 открыт.

20 ноября, 01:13: [начальные root-позы через физику](b12-initial-poses-report.md) установлены в три копии. Живые dog_weak перемещаются через controller, тела/корневые medkit через shell; предварительная проверка всего набора и readback до WORLD_LOADED. 1654 B1.2 checks + 2 сценария, 89 групп B0, B1.1 PASS; сборка exit=0. Приёмка ожидается. Protocol=11, full_applied=0; поток движения/полный ragdoll не включены, B1.2.2 открыт.

20 ноября, 01:05: [начальные scalar-поля](b12-initial-scalars-report.md) приняты. Оба входа: preflight=1/verified=1/rows=5/items=3/dead=1/scalar_applied=1/full_applied=0; bindings/materialization полные, два welcome/unload. В начале connect 10061, затем успешные входы; ошибок восстановления нет. Далее начальные позы с согласованием физики; B1.2.2 открыт.

19 ноября, 23:35: [проверка набора и начальное восстановление scalar-полей](b12-initial-scalars-report.md) установлены в три копии. Medkit uses/condition и game_death уже мёртвой dog_weak применяются до WORLD_LOADED, с повторным чтением; pose/local clock не меняются, full_applied=0. B1.2 1610 checks + 2 сценария PASS, B0 88 групп PASS, B1.1 PASS; сборка exit=0. Игровая приёмка ожидается, protocol=11, B1.2.2 открыт.

19 ноября: [native roundtrip источники проверены стендом](b12-native-roundtrip-report.md): export монстра берёт NET.back, CSB2 — XFORM; runtime/server death clocks записываются отдельно. 23 новых checks, полный B1.2 1560 PASS + 2 сценария бюджета. Исправлена недостижимая проверка порядка load_compare. Exe прежний, повторная игровая проверка не требуется. Далее preflight и контролируемое начальное применение выбранных полей; B1.2.2 открыт.

19 ноября, 23:10: [сравнение загруженного runtime](b12-load-compare-report.md) принято. Оба входа: rows=read=5/unresolved=0 (две dog_weak, три medkit); совпали health/death/uses/condition, различаются две позы и оба clock мёртвой собаки. Bindings/materialization полные, два welcome/unload, ошибок нет. Далее разбор pose/death clocks и начальное применение CSB2; B1.2.2 открыт, applied=0.

19 ноября, 23:05: [сравнение CSB2 с загруженным runtime](b12-load-compare-report.md) установлено в три копии (protocol=11). После bindings, до WORLD_LOADED клиент пишет load_compare без изменения состояния. 1537 checks + 2 сценария бюджета, порядок вызова, 87 групп B0 и B1.1 PASS; сборка exit=0. Игровая приёмка ожидается; B1.2.2 открыт, applied=0/atomic=0/common_world=0.

19 ноября, 22:57: [protocol11 CWB1/CSB2](b12-wire-report.md) принят. Клиент подтвердил verified=1/bundle_rx complete=1 для snapshot=1→2/base=0, 307 bytes; оба совпадают с host checkpoint. Bindings/materialization полные, ошибок нет. Далее native/Lua load roundtrip и точка начального применения; B1.2.2 открыт, common_world=0/atomic=0/applied=0.

19 ноября: [CWB1/CSB2 передаются клиенту, protocol=11](b12-wire-report.md). Четыре части проверяются до установки мира; bundle_rx complete=1/applied=0. 1513 native PASS + 2 сценария бюджета, 87 групп Winsock session PASS, B1.1 PASS, сборка exit=0. Игровая приёмка ожидается; common_world=0/atomic=0, импорт ещё не включён.

19 ноября, 22:47: [host bundle](b12-host-bundle-report.md) принят. Два реальных capture: valid=1/bytes=114, snapshot=1→2/base=0, оба accepted=1; два входа/выгрузки и bindings complete=1. Далее wire-доставка CWB1/CSB2 с проверкой получателя. B1.2.2 открыт, protocol=10/common_world=0/atomic=0.

19 ноября: [CWB1 подключён к host capture](b12-host-bundle-report.md). Pair выдаётся только после успешного seal четырёх частей; status coop bundle valid/bytes/snapshot/base. 1451 native PASS + 2 сценария бюджета; B1.1 PASS; сборка exit=0. Игровая приёмка ожидается, protocol=10/common_world=0/atomic=0. CWB1/CSB2 пока локальны.

19 ноября: реализован [SnapshotBundleManifest четырёх частей](b12-bundle-report.md): единый checkpoint для scop/scoc/COI2/CSB2, CRC/размеры и точная сверка каталога selected lives/parents. 537 новых checks, полный B1.2 1436 PASS + 2 сценария бюджета. Компонент standalone; exe/protocol=10 прежние, игровая проверка не требуется. Далее подключение к настоящему host capture; B1.2.2 открыт.

19 ноября, 22:37: [bind_item roundtrip](b12-item-roundtrip-report.md) принят, B074 fixed. Повтор из меню: два accepted=1/materialization applied=1, bindings complete=1; mirror enforcement=offline_only, scheduled=0. Уточнение: bootstrap=0 после InMap нормально и само по себе не определяет путь входа. B075 остаётся open; B1.2.2 открыт.

19 ноября, 22:32: save/load bind_item подтверждён пользователем, но сетевой прогон выполнен через старый join с уровня (bootstrap=0). Host snapshot/mirror не запускались; AI клиента объясняется этим маршрутом. Сетевая приёмка из меню ещё ожидается; см. [отчёт](b12-item-roundtrip-report.md). Диагностический путь требует явного ограничения/полного bootstrap перед конечным сценарием.

19 ноября: [bind_item roundtrip](b12-item-roundtrip-report.md) подтвердил и исправил stale Lua uses/condition между update и save. 25 проверок PASS, скрипт установлен в три копии; exe/protocol=10 прежние. Игровая приёмка ожидается. Common mirror по-прежнему не восстанавливает эти поля через update; нужен явный CSB2 import. B1.2.2 открыт, atomic=0.

19 ноября: завершён [сводный аудит cut](b12-cut-audit-report.md). Следующий конкретный шаг — Lua roundtrip medkit uses/condition между update и save; выявлен риск устаревших binder-таблиц (пока вывод по коду). Остались пять результатов B1.2.2, перечислены в отчёте. Неподвижный мир клиента/необновляемая чужая экипировка ожидаемы; импорт/B2 впереди. Exe прежний, нового игрового прогона не требуется.

19 ноября, 21:39: [серверные visual/upgrade](b12-visual-upgrade-report.md) приняты. Пользователь подтвердил полный прогон; логи: два входа/выгрузки, оба accepted=1, writes attempts=0/fields failed=0/callbacks failures=0/journal failed=0. Далее сводный аудит границы native/scoc/runtime; B1.2.2 открыт, atomic=0, protocol=10/common_world=0.

19 ноября: добавлено [наблюдение серверных visual/upgrade](b12-visual-upgrade-report.md). 899 native PASS + 2 сценария бюджета, 39 Lua PASS, B1.1 PASS, сборка exit=0. Игровая приёмка ожидается. Далее сводный аудит границы native/scoc/runtime; B1.2.2 открыт, atomic=0, protocol=10/common_world=0.

19 ноября, 21:31: [Lua-записи серверного существа](b12-creature-writes-report.md) приняты. Два входа/выгрузки, оба accepted=1; baseline dogs=1, затем dogs=2/dead_dogs=1. Host writes attempts=0, fields failed=0, callbacks failures=0, journal failed=0. Далее visual/upgrade и согласованность native/scoc/runtime. B1.2.2 открыт, atomic=0, protocol=10/common_world=0.

19 ноября: добавлено [наблюдение Lua-записей существа](b12-creature-writes-report.md): team/squad/group, smart terrain/скорости и torso yaw/pitch. 888 native PASS + 2 сценария бюджета; 30 Lua PASS; B1.1 PASS. Игровая приёмка ожидается. B1.2.2 открыт, atomic=0, protocol=10/common_world=0.

19 ноября, 21:22: совместная приёмка [Lua-векторов и packet readers](b12-packet-read-report.md) пройдена. Пользователь подтвердил полный прогон; логи: два входа/выгрузки, оба accepted=1, writes attempts=0/fields failed=0/callbacks failures=0. Далее аудит остальных CSE exports и согласованности runtime/native/scoc. B1.2.2 открыт, atomic=0, protocol=10/common_world=0.

19 ноября: добавлен [контроль Lua packet readers](b12-packet-read-report.md). 881 native PASS + 2 сценария бюджета; Lua/luabind: 14 vector + 6 packet PASS; B1.1 PASS. Приёмка readers и векторов ожидается совместно (пользователь ещё не проверял векторы). B1.2.2 открыт, atomic=0, protocol=10/common_world=0.

18 ноября: добавлен [контроль записей Lua-векторов](b12-vector-writes-report.md). 881 native PASS + 2 сценария бюджета; 14 сценариев настоящего Lua/luabind PASS; B1.1 PASS. Уточнение: def_readwrite position возвращает копию, pointer-return сохраняет ссылку. Игровая приёмка ожидается; B1.2.2 открыт, atomic=0, protocol=10/common_world=0.

18 ноября, 20:17: [серверное Lua condition](b12-server-condition-report.md) принято. Пользователь подтвердил прогон; логи показывают два входа/выгрузки и два accepted=1. Host writes attempts=0, fields failed=0, callbacks failures=0, journal failed=0. Далее изменяемые Lua-векторы; B1.2.2 открыт, atomic=0, protocol=10/common_world=0.

18 ноября: закрыта прямая запись [серверного Lua condition во время capture](b12-server-condition-report.md). B1.2: 858 PASS + 2 сценария бюджета; B1.1 PASS. Игровая приёмка ожидается. Далее изменяемые Lua-векторы; atomic=0, B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: [отметки записи внутри save-callback](b12-capture-writes-report.md) приняты по игровому прогону пользователя и положительному захвату: writes attempts=0, fields failed=0, boundary accepted=1, journal failed=0. Текущие логи содержат один успешный вход/выгрузку и ранний connect 10061 с последующим успехом; повторный вход подтверждён пользователем, отдельно логом не подтверждён. Далее Lua-экспорт CSE properties/изменяемых ссылок; atomic=0, B1.2.2 открыт.

18 ноября: добавлены [отметки записи выбранных объектов внутри save-callback](b12-capture-writes-report.md): guard-входы состояния и native notifications отмечают снимок невалидным, не блокируя действия хоста. B1.2: 843 PASS + 2 сценария бюджета; B1.1 PASS. Игровая приёмка ожидается. Далее Lua-экспорт CSE properties/изменяемых ссылок; atomic=0, B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: [контроль полей между save-callbacks](b12-callback-fields-report.md) принят: objects=6/checks=1170/reads=7020/failed=0, оба снимка accepted=1, callbacks failures=0, journal failed=0. Пользователь подтвердил прогон; оба входа/выгрузки сохранны. Далее контроль изменяющих API во время capture для ABA внутри callback. atomic=0, B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: добавлен [контроль выбранных полей между save-callbacks](b12-callback-fields-report.md), включая личные dog_weak/medkit: обнаруженное изменение запрещает Pair даже без journal hook. B1.2: 824 PASS + 2 сценария бюджета; B1.1 PASS. Игровая приёмка ожидается. ABA внутри одного неперехваченного callback остаётся пределом; далее контроль изменяющих API во время capture. atomic=0, B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: [отказ при ошибке save-callback](b12-save-callback-report.md) принят: оба снимка accepted=1, callbacks failures=0, journal failed=0/save_rejected=0; два входа/выгрузки, bindings сохранны. Пользователь подтвердил прогон. Далее согласованность успешных callbacks; atomic=0, B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: реализован [отказ снимка при ошибке save-callback](b12-save-callback-report.md): пойманные исключения binder save/relevant и общего ALife save запрещают публикацию Pair. Native B1.2: 781 PASS + 2 сценария бюджета; B1.1 PASS. Игровая приёмка ожидается. Успешные callbacks ещё требуют проверки согласованности; atomic=0, B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: [обязательная проверка границы захвата](b12-capture-boundary-report.md) принята: оба входа unchanged=1/baseline_valid=1/accepted=1, journal failed=0/save_rejected=0, CSB2 с трупом dog_weak. Пользователь подтвердил весь прогон. atomic=0 сохраняется: далее согласованность native/Lua save callbacks. B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: добавлены [обязательные проверки границы захвата](b12-capture-boundary-report.md): Scope/мир/кадр/sequence/pending Ready, обязательная CSB2 и очистка Pair при отказе. B1.2: 767 PASS + 2 сценария бюджета; B1.1 PASS. Игровая приёмка ожидается. atomic=0: согласованность save callbacks ещё не доказана. B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: [поля смерти в начальном состоянии CSB2](b12-death-baseline-report.md) приняты: два baseline valid=1/dead_dogs=1 (1 dog_weak, 3 medkit), два входа/выгрузки и bindings complete=1. Пользователь подтвердил прогон. Status-строк в сохранённых логах нет, journal failed=0 по ним не заявляется. Далее согласованная граница save/callbacks; B1.2.2 открыт, protocol=10/common_world=0.

18 ноября: реализованы [поля смерти в начальном состоянии CSB2](b12-death-baseline-report.md), включая SelectedReady; проверены отказ чтения удалённой жизни и запрет её запоздалой Death. B1.2: 747 PASS + 2 сценария бюджета; B1.1 PASS. Игровая приёмка ожидается. Protocol=10/common_world=0; B1.2.2 открыт, далее согласованная граница save/callbacks.

17 ноября: [завершение Die dog_weak](b12-death-report.md) принято: host dog_death emitted=2/tracked=2, journal failed=0; клиент emitted=0, два входа/выгрузки и сохранные bindings. Пользователь подтвердил весь прогон. Далее death-поля начального состояния и согласование удаления. B1.2.2 открыт, protocol=10/common_world=0.

17 ноября: реализовано [завершение Die точной dog_weak](b12-death-report.md): билет жизни до callbacks, запись итогового здоровья/времени после callbacks, защита повтора и смены жизни. Native B1.2: 707 PASS + 2 сценария бюджета. Игровая приёмка принята (см. актуальную запись выше); protocol=10/common_world=0, B1.2.2 открыт. Далее включить death-поля в начальное состояние и согласовать удаление.

17 ноября: [запись condition аптечки](b12-condition-report.md) принята: пользователь подтвердил прогон, journal failed=0, оба baseline valid=1 (5 аптечек), два входа/выгрузки, bindings сохранны. Положительная запись condition проверена native-стендом; игровой прогон проверял регрессию личных действий. Далее завершённая смерть выбранного мутанта. B1.2.2 открыт, protocol=10/common_world=0.

17 ноября: реализована [запись condition аптечки](b12-condition-report.md) после SetCondition/ChangeCondition. B1.2: 687 проверок + два сценария бюджета PASS; B1.1 PASS. Игровой прогон принят (см. актуальную запись выше). Далее завершённая смерть/удаление; B1.2.2 открыт, protocol=10/common_world=0.

17 ноября: [состояние после создания runtime](b12-ready-report.md) принято пользователем и проверено по логам: selected_ready emitted=2/pending=0/cancelled=0, journal failed=0, два входа/выгрузки. Пользователь создавал собак сам; лог содержит спавн точной dog_weak. Далее оставшиеся изменения выбранных полей и завершённая смерть/удаление. B1.2.2 открыт, protocol=10/common_world=0.

17 ноября: [начальная таблица выбранных полей](b12-baseline-report.md) принята: два valid=1 baseline, по 7 dog_weak и 4 medkit (11 строк/876 bytes), journal failed=0; два входа/выгрузки, bindings сохранны. Далее завершённое состояние динамического Spawn после callbacks — продолжение первого из шести укрупнённых пунктов. B1.2.2 открыт, protocol=10/common_world=0.

17 ноября: реализовано [чтение выбранных полей после создания runtime](b12-ready-report.md): очередь SelectedReady после spawn callbacks, проверка жизни/указателя перед чтением, отмена удалённых объектов. Native B1.2: 666 PASS + 2 сценария бюджета; B1.1 PASS. Игровая приёмка пройдена (см. актуальную запись выше). B1.2.2 открыт, protocol=10/common_world=0.

Текущая принятая сборка 17 ноября: [mirror-ветки binders мутанта/предмета](b11-mirror-binders-report.md), protocol=10. Пользователь подтвердил весь прогон без пропусков; по логам два входа/выхода, сохранные привязки и личный тайник, ошибок Lua/fatal не найдено. Далее итоговая оценка границы B1.1 для выбранного сценария и подготовка B1.2. Полный общий мир ещё не реализован, common_world=0.

17 ноября: [net_spawn-аудит dog_weak/medkit](b11-netspawn-audit.md) завершён. Runtime-регистрация предшествует Lua binders; новый общий bypass не нужен. Следующий подшаг — mirror-ветки загрузки/очистки мутанта и обновления общего предмета, защита SetRemainingUses. Exe не менялся, текущая принятая сборка — transform, protocol=10.

Текущая принятая сборка 17 ноября: [позиция/поворот/модель/upgrade](b11-transform-report.md), protocol=10. Пользователь подтвердил весь прогон; два входа/выхода, сохранные привязки, личный тайник и direct_state blocked=30/29. Следующий подшаг — net_spawn выбранного мутанта/предмета перед итоговой границей B1.1. common_world=0.

17 ноября: [проверка оставшихся фабрик/callbacks](b11-final-boundary-audit.md) выполнена по исходникам. Следующий подшаг — защита прямой позиции/поворота/модели и upgrade общих объектов; затем проверка net_spawn выбранного мутанта/предмета и итоговая граница B1.1. Установленный принятый exe не менялся (protocol=10).

Текущая принятая сборка 17 ноября: [прямой root-спавн сервера](b11-server-root-report.md), protocol=10. Пользователь подтвердил весь прогон; два входа/выхода, сохранные привязки и разрешённый личный тайник. Server_root blocked=0 в игре; отказ проверен native-стендом. Далее проверка внутренних фабрик/callbacks выбранного сценария перед итоговой приёмкой B1.1. common_world=0.

Текущая принятая сборка 17 ноября: [root-фабрика A-Life](b11-root-factory-report.md), protocol=10. Пользователь подтвердил прогон; два входа/выхода, сохранные привязки, personal_allowed=1 при создании тайника. Blocked=0 в игре; отказ проверен native-стендом. Следующий вход — прямой root server spawn со служебными исключениями. B1.1 не завершён, common_world=0.

Текущая принятая сборка 17 ноября: [явные личные root-контейнеры](b11-personal-roots-report.md), protocol=10. Пользователь подтвердил весь прогон; лог подтверждает создание inv_backpack, сохранные привязки и два входа/выхода. Новое создание hidden_box отдельно логом не подтверждено. Следующий шаг — применение политики root-спавна в фабрике с сохранением проверенного личного пути. Общий запрет пока не включён; B1.1 не завершён, common_world=0.

Текущие принятые Lua-правки 16 ноября: [источники создания групп/участников](b11-squad-sources-report.md), exe/protocol=10 прежние. Пользователь подтвердил весь прогон; по логам два входа/выхода, сохранные привязки и online-план, spawn_root=0. Следующая работа — политика движкового root-спавна по секции вне покрытых источников, включая отдельное разрешение личных контейнеров. B1.1 ещё не завершён, common_world=0.

Текущая принятая сборка 16 ноября: [spawn_id и безопасный отказ создания групп](b11-spawn-id-report.md), protocol=10. Пользователь подтвердил весь прогон; по логам два входа/выхода, spawn_root=0, spawn_id blocked=0 (специальный отказ проверен native-стендом). Следующий подшаг — политика root-спавна по секции и обработка отказов внешними потребителями create_squad. B1.1 ещё не завершён, common_world=0.

Текущая принятая сборка 16 ноября: [свежий серверный спавн у общего владельца](b11-server-spawn-report.md), protocol=10. Пользователь подтвердил весь прогон; два входа/выхода, runtime_bolt_allowed=30 на каждом, protected_blocked=0 (отказ проверен native-стендом), spawn_root=0. Следующий подшаг — root/spawn_id и обработка отказов вызывающими Lua-цепочками. B1.1 ещё не завершён, common_world=0.

Текущая принятая сборка 16 ноября: [прямое состояние и смерть](b11-direct-state-report.md), protocol=10. Пользователь подтвердил весь прогон; два входа/выхода по логам, direct_state blocked=21 на каждом, spawn_root=0. Следующий подшаг — политика создания объектов с явными исключениями. B1.1 ещё не завершён, common_world=0.

Текущая принятая сборка: [защита скриптового респавна/начальной популяции](b11-population-report.md), protocol=10. Два входа подтверждены: spawn_root=0, population blocked=4231/438; после прогулки сохранены 1513 привязок и 1507 online-объектов. Аудит завершён; [остаток B1.1 и порядок реализации](b1-contract.md) уточнены. Следующий подшаг — защита прямых изменений состояния и смерти общих объектов. common_world=0.

# Anomaly co-op — документация

[Диагностика прямых мутаций](b11-mutation-audit-report.md) завершена: два входа показывают удаления и создание предметов NPC при остановленном AI. [Защита удаления общих объектов](b11-delete-gate-report.md) принята в узком объёме трёх входов; [защита ownership](b11-ownership-gate-report.md) также принята; [запрет attached ALife spawn у общих владельцев](b11-attached-spawn-report.md) также принят; [защита hit-событий](b11-hit-gate-report.md) принята; [защита GE_TRANSFER_AMMO](b11-ammo-transfer-report.md) принята; [защита прямого удаления и обязательная очистка](b11-direct-clear-report.md) принята; [защита скриптового респавна и начальной популяции](b11-population-report.md) принята; далее оставшиеся spawn/callback пути. Изоляция обычного AI сталкеров и мутантов принята; импорт состояния NPC относится к B1.2.

Навигация по документации. Статус передачи проекта уточнён 13 ноября 2026.

Текущая работа: [slice-a.md](slice-a.md), затем [план нескольких локаций](multilocation-plan.md). Пользователь 13 ноября подтвердил этот порядок и работающее соединение этапа 2. Старые отчёты и граф не доказывают готовность кода после отката.

Текущая контрольная сборка — [B1.1: каталог жизни A-Life](b11-life-report.md), протокол 8; три реальных снимка прошли проверку уникальности, пользователь подтвердил игровую и одиночную регрессию. Подшаг принят; B1.1 целиком ещё не завершён. Предыдущая диагностика доменов проверена на настоящем снимке (26250 объектов, invalid=0). Предыдущий подшаг [Scope](b11-report.md) принят. Подшаг Scope принят пользователем; ранее принят [B0.3](b03-report.md), протокол 7. B0 принят пользователем 14 ноября, включая возврат, сохранение профиля и одиночную регрессию. Переходы в сессии остаются заблокированы до C. B0.1 и исправленная основа B0.2 приняты пользователем.

Текущая работа — [B1](b1-contract.md), начат [реестр B1.1](b11-report.md). Ранее принят [этап 5](stage5-report.md). Финальный прогон также закрыл [этап 6 — приёмку slice-a](slice-a-acceptance.md). Вход из главного меню реализован и принят в B0. Этап 4 разрешён пользователем к переходу с открытым B069 и оговорёнными будущими функциями; [результаты](stage4-report.md).

Предыдущие принятые этапы: [этап 3](stage3-report.md), [этап 2](stage2-report.md).

Читать по порядку:

1. [Решения](decisions.md) — что уже согласовано и что сознательно отложено.
2. [Порядок работы](work-order.md) — что делать следующим и какой результат должен быть виден.
3. [Сборка](build.md) — что уже пробовали собрать и чем кончилось.
4. [Откаты](backups.md) — как сохранять и возвращать движок. Каталог копий: `E:\utor dwnlds\Anomaly\Backups`.
5. [Сеть, первый кусок](coop.md) — двое на одной карте: команды и что должно быть видно.
6. [Модули правки](modules.md) — какие наши файлы за что отвечают.
7. [Журнал багов](bugs.md) — что ломалось, статус фикса; вести при каждом репорте/проверке.
8. [Матрица синка](sync-matrix.md) — статус A–K (кроме квестов).
9. [Отчёт тестов](test-report.md) — последний прогон `coop_test` / autotest.

Контракт первого среза после отката движка: [slice-a.md](slice-a.md). Это отдельное соглашение от 12 ноября 2026. `decisions.md` им не переписан. Две копии без сессии поднимает [run-two.ps1](run-two.ps1), отчёт — `stage1-last-run.txt`.

Дерево на диске:

| Путь | Что это |
|---|---|
| `Engine\xray-monolith` | Публичный исходник движка, ветка работы `all-in-one-vs2022-wpo` |
| `Game` | Чистая Anomaly 1.5.3, базы запакованы. Полигон. Не GAMMA |
| `Game copy`, `Game copy 2` | Те же базы и тот же exe. У каждой свой `appdata`. Вторая копия входит в пару этапа 1, третья остаётся запасной |
| `Docs` | Эта документация |
| `Backups` | Копии файлов перед правками движка и перед заменой exe |

Код xrRazom не используем как основу. Его скрипты и exe лежат отдельно и в эту работу не копируются. В публичном дереве нет `XrrPlayers` / `XrrNet`: это C++ закрытого форка `develop-mt`.
