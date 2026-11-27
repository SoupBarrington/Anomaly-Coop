# B1.2.4: native import dog_weak, protocol 18

21 ноября 2026. Выполнено автономно по поручению пользователя, включая реальные игровые прогоны. Чистая сборка и probe установлены во все три копии. SHA256 exe: `D6904675CAD0F69B267907CA6E8A8B7A4CEDA2E6CE7D9A7A9FE8929892C9E4D9`; manifest: `.graphify-build/dog-import-install.json`.

## Поддержанный путь

Новая **живая root dog_weak** после подключения клиента: RegistryAdd → CRD1 с native STATE → клиентское выделение ID → native CSE_ALifeMonsterBase без Lua factory/регистрационных callbacks → привязка жизни/реестр/сервер/runtime → начальные поля и поза с readback → ACK. Далее работают позы, существующий поток смерти с физическим телом и удаление root-объекта. Medkit сохраняет прежний путь.

Общий planner и отложенный removal теперь допускают ровно dog_weak и medkit. При удалении по-прежнему проверяются Scope, registry life, server pointer, root/leaf/story constraints; ACK отправляется только после runtime net_Destroy/relcase, освобождения server/registry и привязки. Новые классы по одному имени секции автоматически не допускаются.

Для native dog проверяются v128 STATE/UPDATE, graph/node, класс и модель, положительное здоровье, отсутствие parent и saved ragdoll. NativeDogLayout отделяет две строки se_monster от native STATE; размер STATE переписывается, UPDATE сохраняется. У native mirror нет серверной Lua-симуляции, поэтому эти Lua-поля не загружаются в базовый C++-класс.

Первое подключение намеренно ограничено независимой живой собакой: внешние references (restrictions/killer/smart terrain/special object) отклоняются. Optional sentinel сохраняется, physics source на саму собаку переназначается на новый client ID. Никакой host ID не переносится как предположительно правильный local ID. Рождение уже мёртвой собаки, saved bones и полноценный Scope resolver внешних ссылок остаются следующими работами; это ограничение не мешает смерти собаки ПОСЛЕ успешного импорта.

## Два дефекта, найденных игровыми тестами

1. Root replay вызывал selected planner на каждой State-записи отдельно. Реальная смерть содержит сначала health<=0, затем completed death: промежуточное состояние ошибочно давало UnstableLife. Теперь contiguous State-группа проверяется целиком, сохраняя порядок и барьеры ownership/lifecycle. Весь диапазон предварительно проверяется на sequence/shape/size. Одинокий health<=0 без death по-прежнему отклоняется. Добавлен регрессионный тест.
2. Матрица root физического трупа из реального лога имела dot(axis,axis) около 1.005–1.007 и determinant 1.0093. Она возникает при реконструкции позы через animated-bone inverse и не является требованием передавать масштаб мира. Строгий wire validator закономерно отклонял такой root_pose.

Для трупов введена ограниченная canonical rigid pose: finite, dot-error<=0.02 и determinant-error<=0.03, затем ортонормирование. Reflection, degenerate и большой scale отклоняются; трансляция сохраняется. Это применяется к authority sample/baseline и client readback только для dead dog. Wire-проверка rigid transform остаётся строгой. Клиент перемещает shell жёсткой delta между canonical current и target через TransformPosition, сохраняя внутреннюю форму тела; проверяет canonical readback. Простое увеличение допуска wire или растягивание shell не применяются.

Стенд включает точную матрицу из сбоя, extracted production writer, математическое умножение трансформаций, проверку readback и отрицательные случаи. Диагностика отказавшей записи сохраняет ограниченный hex-prefix (до 64 байт).

## Что проверено автоматически в игре

На двух настоящих процессах, чистый Кордон из существующего autosave, клиент всегда из главного меню:

- Menu join, kit/InMap, создание новой dog_weak после входа, native read и materialized verified=1, последующие позы.
- Живую собаку удалил host-side таймер: клиент root removed verified=1, ACK, InMap.
- На protocol18: новая собака, смерть по штатному Lua kill на хосте, client `mirror death applied=1 verified=1 lua_callbacks=0`, последующие corpse poses и удаление тела.
- Только клиент leave/rejoin при непрерывном хосте: snapshot2/player3, затем заново создание → смерть → физическое тело → удаление. Оба прогона прошли; второй до ACK head196.
- Root medkit после того же реконнекта: создание/удаление прошли, итоговый ACK head211.
- Leave хоста вернул клиента в Idle; отдельный одиночный save/load `agent_dog_tmp` прошёл; оба процесса штатно завершены через quit.

Основное доказательство: `.graphify-build/dog-import-run/host-pass.log` и `client-pass.log`. Предыдущие контролируемые отказы сохранены отдельно там же. Визуальная оценка анимации/костной позы не заявляется; доступ к захвату окна ранее не работал. Host god mode использовался только для защиты тестового actor от новой собаки, а не как проверка урона игроку; настройка восстановлена.

Прогоны выполнялись на временном exe с локальным каналом консольных команд; последняя игровая версия уже protocol18. Финальный exe отличается удалением этого канала. Исходный GamePersistent побайтно восстановлен, полная чистая сборка завершилась exit0.

## Стендовые проверки

- `.graphify-build/dog-ragdoll-b12.txt`: полный B1.2 PASS, включая native root pose/tail 97 checks, root removal 21, selected spawn/admission 2292.
- `.graphify-build/dog-import-final-b0.txt`: 104 группы PASS, включая реальный socket transport и отсутствие ACK до завершения удаления.
- `.graphify-build/dog-import-lua.txt`: LuaJIT PASS, старые medkit/parent сценарии и новые dog lifecycle/death probes.
- `.graphify-build/dog-import-clean-build.txt`: полная сборка exit0.

Добавлены публичные opt-in команды probe: `run_string coop_parent_probe.auto_dog_lifecycle()` и `run_string coop_parent_probe.auto_dog_death()`. Вторая создаёт новую собаку, через 3 секунды после materialization check вызывает смерть, позже удаляет именно эту жизнь. Длительность около 26 секунд игры. Требуются host, вошедший клиент, -dbg и закрытая консоль. Сам helper не доказывает client ACK: сверять оба лога. Точная новая оболочка auto_dog_death проверена Lua-стендом; игровой сценарий выполнен агентом эквивалентными командами создания и kill.

## Очистка и следующие работы

Удалены временный engine mailbox, его файлы/PowerShell controller, два временных Lua-адаптера и отдельный save; пользовательские user.ltx/coop metadata восстановлены. Предсуществующие saves не удалялись. Оставлены исходники изменений, штатный opt-in probe, резервные копии и доказательные логи.

Не закрывать весь B1.2: остаются external-reference resolver и native dead-birth dog, attached new medkit, birth→ownership/removal в одном окне, доменные переходы и общая приёмка snapshot/catch-up. Остальные классы NPC/мутантов/предметов расширяются по B1.4 с собственными STATE/UPDATE/binder policies. Лут по запросу клиента/урон клиента — B1.3; экипировка/выстрелы — B2. Отложенные пользовательские проверки записаны в `pending-game-tests.md`.
