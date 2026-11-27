20 ноября, 04:10: визуальная приёмка отдельных drop/take общей medkit на открытой земле ПРОЙДЕНА, protocol=16. Пользователь подтвердил появление и исчезновение предмета в обеих копиях. Логи: life=27320, owner host_life=19502; два полных Parent применены с verified=1; восемь live-окон и пустое bootstrap-окно имеют одинаковые capture/apply/ACK, непрерывная цепочка base0→head11. journal failed=0; leave завершился applied=journal=11/retained=1; ошибок coop/Lua/fatal нет. Архив `.graphify-build/b12-parent-visual-acceptance/`, hashes и цепочки в chains.json. Этот сценарий закрыт; B1.2 целиком не завершён. Быстрые составные host-переносы, новые/удалённые lives и общие↔личные вещи остаются открытыми. Этот короткий прогон не является новой отдельной приёмкой rejoin/solo-regression.

20 ноября, 04:05: повторная проверка исправленного protocol=16 подтвердила две пары drop/take общей medkit (life=27289, owner host_life=19369). Все 14 live-окон и одно пустое bootstrap-окно совпали capture/apply/ACK от base0 до head20; четыре Parent применены с verified=1. При выбросах root shell присутствует и проходит readback; при подборе roots/shells возвращаются к нулю. journal failed=0, bindings complete=1/unavailable=0, нормальный leave с applied=journal=20. Архив: `.graphify-build/b12-parent-catalog-acceptance/`, цепочки и hashes в chains.json. Пользователь не заметил аптечку на земле. Видимость и отсутствие провала остаются НЕ подтверждены; координаты предмета в этом прогоне не залогированы, гипотеза о поле дома не установлена. Полностью закрывать игровую приёмку пока нельзя; нужен короткий визуальный drop/take рядом с NPC на открытой земле и status до обратного take.

Исправленный exe установлен во все три копии, SHA256 `1E256C43AAD9B2256FE816E5372440E982A7ADFBAEE41ADD41164E1C2297DD41`; build exit=0. Manifest: `.graphify-build/b12-parent-catalog-fix-installed.json`.

20 ноября, исправление после первой игровой проверки protocol=16: drop отключал клиента с UnsupportedKind (sequence=1, life=27210); при повторном входе take дал тот же отказ на sequence=7. Причина — capture_ids очищается в конце coop_world_snapshot, а новый источник Parent ошибочно использовал эту временную таблицу после снимка. Добавлен отдельный parent_catalog: публикуется только после успешной проверки/запечатывания снимка, переживает cleanup временных данных, обновляет родителей после полных событий и очищается при начале/конце журнала. Native regression теперь очищает capture_ids перед реальным commit/capture; source-order check контролирует публикацию до очистки. B1.2 5948 checks + 2 сценария PASS. Protocol остаётся 16, игровая приёмка не пройдена и требует повторения на исправленном exe. Логи исходного отказа: `.graphify-build/b12-parent-delivery-failure/{host,client}.log`. Отдельная Lua-ошибка относится к `run_script coop_parent_probe.take()`; для вызова функции нужен `run_string coop_parent_probe.take()`.

# B1.2 — полный Parent event и применение общей medkit

20 ноября 2026. Protocol=16. Доставка CJR2 и runtime подключены; игровая приёмка ожидается. B1.2 остаётся открытым.

## Событие и доставка

`coop_parent_event.h`: payload v1, 94 байта — версия, previous host_life и полная 89-байтная SelectedState. Новый parent_life повторяется в заголовке CJR2 и обязан совпасть с payload. Запись содержит uses/condition/max_uses, graph/node и root pose при выбросе. Проверяются точная medkit, разные прежний/новый владельцы, жизнь, размеры/версия, числовые ограничения и жёсткость матрицы. Разбор транзакционный; повреждённый payload не меняет output.

Хост заменяет RegistryParent полноценным Parent только для уже классифицированной common/online medkit и известных common/online владельцев из каталога снимка. После server commit сохраняется pending; захват ждёт соответствующего runtime H_Parent. Старый root transform не публикуется. Незавершённый runtime-переход ждёт до 5 секунд, затем journal_failed; снимок при pending отвергается. При завершении публикуется полное событие и обновляется текущая топология capture_ids. Scope/каталог не расширяются догадками. Личные вещи и неизвестные жизни не становятся общими через этот путь.

SelectedWindowReplay использует PlanOwnership: события применяются в sequence-порядке, каждое проверяет previous против накопленного состояния. Parent между двумя State или в соседних окнах не требует пары служебных записей. План сохраняет before/after каждого перехода; ACK остаётся после успешного runtime writer/readback. При ошибке окно не подтверждается, mirror выгружается. Старые StableOnly и PlanDogDeath сохраняют ограничения своих вызывающих сторон.

## Применение

Перед мутациями проверяются весь каталог/циклы, host-life → local-life привязки, возможность владельца хранить инвентарь, карта и navigation bounds. Первый переход каждой вещи проверяет настоящий server ID_Parent, runtime H_Parent, m_pInventory, единственное наличие в m_all/m_ruck и server children. Только точная полезная medkit в рюкзаке NPC; слот/пояс и пустая аптечка сейчас отвергаются.

Узкий writer обновляет серверных родителей/children, inventory lists, m_pInventory/placement, processing state, вес/инвалидацию инвентаря, runtime и server navigation, физику и SnapshotBindings. Число использований восстанавливается до пересчёта веса. H_SetParent используется только после проверок точной medkit/Useful: её H callbacks поддерживают физику, видимость и AI location; owner Take/Drop handlers, OnItemTake/OnItemDrop, Lua/loot и сетевые ownership events не вызываются. Общие guards не выключаются. При выбросе shell получает авторитетную матрицу, затем проверяется; финальные scalars/poses всего окна также проходят readback.

## Проверки

- B1.2: 5947 checks PASS, два pose-budget сценария и source ordering.
- B0: 103 группы PASS; настоящий session-код получает attach/detach через CJR2 и подтверждает после writer; отказ writer закрывает сессию.
- B1.1 PASS; сборка DX11-AVX exit=0. Lua probe проверен компилятором LuaJIT на синтаксис.
- Новый codec/window/bindings стенд: 423 проверки. Проверяется разбиение на окна, доставка по одному байту, previous mismatch в поздней записи без единого вызова writer, отсутствие advancement при ошибке, повтор sequence, обновление binding topology и отказ actor/cycle.
- Native runtime helper: 29 проверок, включая owner→root/root→owner/owner→owner, inventory/children, дублирование, плохую placement, отсутствие mirror, физический readback и вес после восстановления uses.
- Host capture: реальные queue/commit/capture функции проверены на задержку runtime-parent, полное attach/detach событие с позой и timeout.

Логи: `.graphify-build/parent-delivery-{build,b12,b0,b11}.txt`. Source backup: `Backups/2026-11-20-033945-before-parent-delivery`. Точные установленный hash/время/backup — `.graphify-build/b12-parent-delivery-installed.json`.

## Границы и открытые пункты

Полный payload означает завершённое событие в данном узком наборе классов, а не готовый общий лут. Common ↔ Actor/Personal требует B1.3 и здесь не поддержан. Новые/удалённые lives, RegistryAdd/Remove/SelectedReady, неизвестные секции и неполные RegistryParent по-прежнему не получают молчаливого ACK. AI/анимации и сглаживание не менялись.

Источник пока допускает один незавершённый server-parent commit на жизнь: если ещё до runtime-завершения приходит второй commit той же вещи, journal_failed вместо выдумывания промежуточной позы. Это ограничивает быстрые составные TransferItem/TakeItem из чужого инвентаря (в движке они могут дать reject+take за один проход). Runtime/planner умеют несколько последовательных Parent в окне и прямой owner→owner, но это не доказывает захват таких составных host-операций. Для приёмки используются отдельные drop и take с паузой. Следующий разбор источников должен решить этот случай без потери порядка/позы.

## Игровая приёмка

Новый optional `Docs/runtime/b12/coop_parent_probe.script` установлен в три копии. Самостоятельно не запускается. Только по явной команде выбирает ближайшего живого NPC в 40 м и его medkit; если её нет, создаёт одну **до host/join**, чтобы она попала в исходный снимок. Скрипт не ослабляет guards и не подбирает вещь игроком.

1. Хост: чистый Кордон, рядом NPC; до host выполнить `run_string coop_parent_probe.prepare()`, дождаться сообщения prepared. Если run_string неизвестен, запустить хост с `-dbg` (штатное условие регистрации этой команды).
2. host; Game copy — join из главного меню, дождаться InMap.
3. На хосте `run_string coop_parent_probe.drop()`, закрыть консоль, подождать 3–5 секунд. Аптечка должна появиться на земле в обеих копиях.
4. На хосте `run_string coop_parent_probe.take()`, снова 3–5 секунд. В обеих копиях предмет должен исчезнуть с земли и вернуться в инвентарь NPC. Повторить drop можно для проверки нового физического shell.
5. status на обеих сторонах; leave/rejoin клиента, leave хоста; без сессии обычный подбор/выброс, лечение, чистый save/load.

Не делать TransferItem или drop/take одновременно, не создавать новые выбранные lives после подключения, не забирать общую аптечку игроком. При первом сбое остановить проверку и сохранить логи. Ожидаемые записи: host `coop parent captured`, client `coop parent applied ... verified=1`, продолжение точных CJR2 ACK. Приёмка пока не объявляется пройденной.
