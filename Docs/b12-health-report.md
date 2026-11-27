# B1.2.2 — фактически записанное runtime-здоровье dog_weak

17 ноября 2026. Подключено наблюдение здоровья точной секции dog_weak и добавлена диагностика последней записи. Capture остаётся частичным: B1.2.2, импорт и окончательная граница снимка не завершены; protocol=10/common_world=0. Игровая регрессия подтверждена пользователем; запись dog_health подтверждена логом.

## Реализация и порядок

`CEntityConditionSimple::SetHealth` стал виртуальным, `CEntityCondition::SetHealth` переопределяет его: читает прежнее здоровье, вызывает базовое присваивание и уведомляет capture. Это сохраняет путь `CEntity::SetfHealth` через указатель CEntityConditionSimple, прямые вызовы conditions.SetHealth, применение рассчитанного delta в UpdateCondition и установку -1 в CEntity::Die. Инициализация в конструкторе базового класса вызывает базовый setter, не обращаясь к ещё не установленному m_object. Стенд компилирует реальный базовый класс/конструктор и проверяет этот порядок.

Уведомление не меняет здоровье, иммунитеты, heal/Hit, clamp или порядок игровых callbacks. Оно наблюдает каждое присваивание: промежуточное значение перед clamp и конечное значение могут дать две записи. Это абсолютное runtime health, **не запрос урона и не подтверждение завершения всех процедур смерти**. CEntity::Die после SetfHealth продолжает изменения регистрации/группы, а CEntityAlive — callbacks и физику; они не объявлены завершёнными данной записью.

`coop_world_committed_dog_health` требует активный authority registry, текущий runtime pointer в Level.Objects, точные runtime/server секции dog_weak и зарегистрированную жизнь. Проверка runtime-регистрации идёт до чтения секции; пустая секция безопасно пропускается. Нет записи для равного здоровья, других секций, незарегистрированного объекта или клиента без authority journal. Неизвестная жизнь/NaN/Infinity результата переводят capture в failed, но не исправляют здоровье игры скрытым образом.

Private State payload: версия 1, поле 2, затем абсолютный float32 в little endian (6 bytes). Переход через ноль отражает g_Alive по здоровью, не добавляет отдельный Died. Поза, офлайн CSE health, финализация Spawn/смерти и завершённое состояние физики остаются следующими границами. Нормальный UpdateCondition вызывается из shedule_Update; Engine.Sheduler.Update идёт в CGamePersistent::OnFrame. Общая thread-safety произвольных внешних/mod-вызовов этим шагом не заявляется.

## Диагностика

Journal.latest возвращает копию последней удержанной записи без изменения cursor/ACK. Status печатает `coop journal last sequence/kind/life/parent_life/bytes/tag`. Для health State tag=2 дополнительно `dog_health` и `alive`. Это позволяет отличить последнюю RegistryParent от RegistryAdd/Remove и health; вывод не является полным trace всех событий.

## Проверки

`Docs/test-b12.ps1`: **193 journal + 147 checkpoint + 55 native capture = 395 PASS**. Native-стенд включает настоящий CEntityConditionSimple, его constructor/destructor, override setter и capture-функцию. Проверены виртуальная диспетчеризация через базовый указатель, безопасная инициализация, float payload, noop, положительное/отрицательное здоровье и обратный переход, точная секция, runtime pointer, пустая секция, неизвестная жизнь, NaN без изменения поведения игры, отсутствие сессии и пустая latest после end. Предыдущие lifecycle/parent/medkit проверки сохранены.

`Docs/test-b11.ps1` PASS, `.graphify-build/b12-health-b11-tests.txt`. Полный игровой бой и завершение смерти стенд не эмулирует. Изменение виртуального метода требует полной сборки всех использующих его единиц; лог `.graphify-build/b12-health-build.txt`.

Исходники до изменений: `Backups/2026-11-17-145108-before-dog-health-journal`. Lua не менялась.

## Приёмка

Нужны host/join из меню, бой с собакой на хосте и status после попаданий, личное получение урона/лечение на обеих сторонах, rejoin/leave, вне сессии обычный бой/лечение и чистый save/load. Отсутствие рядом точной dog_weak означает, что игровая health-запись не подтверждена; это следует честно отметить по kind/tag/health в логе, а не считать любой бой доказательством. Клиентский импорт здоровья всё ещё не включён.


Полная сборка exit=0; установлено во все три копии. SHA256 85C49D85FBBF3A63457D666E2142EE999782155C4D753D7C641C8D1B77646C1B, размер 26797056. Бэкап exe: Backups\2026-11-17-145512-before-health-journal-install; manifest .graphify-build/b12-health-installed.json.

## Приёмка 17 ноября

Пользователь подтвердил весь запрошенный прогон без указанных пропусков: «Всё прошло». Лог хоста 15:02:49, клиента 15:02:47. Два успешных снимка и две materialization с online=planned=1527, applied=1; два session close и две выгрузки mirror на клиенте. В status records=observed=26527, complete=1, common=live=1553, unavailable=0, unresolved=0, failed=0.

Подтверждена настоящая запись здоровья: host journal active=1, sequence=8, records=8, bytes=40, failed=0, save_rejected=0; последняя запись kind=state, life=26563, bytes=6, tag=2, dog_health=-1, alive=0. Следующий status: sequence=9, bytes=42, kind=registry_add, life=26567, tag=1 (dog_weak). Это отдельно подтверждает health capture и регистрацию выбранной секции в игровом exe. У клиента journal active=0.

FATAL ERROR, SCRIPT ERROR, stack trace и Lua error не найдены. Есть два штатных отказа команд: reject load from InMap и host refused: not Idle; их нельзя считать отсутствующими ошибочными строками, но они соответствуют ограничениям активной сессии, а пользователь сбоев не сообщил. Подшаг принят. Значение здоровья -1 не доказывает завершённость всех death callbacks/физики и не означает включённый импорт; B1.2.2 целиком остаётся открытым.