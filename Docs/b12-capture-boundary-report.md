# B1.2.2 — обязательные проверки границы захвата

18 ноября 2026. Закрыт путь публикации Pair при невалидной начальной таблице; добавлена проверка идентичности мира/Scope/кадра и незавершённых runtime-созданий. Protocol=10/common_world=0. Это необходимые условия захвата, **не доказанная атомарность**, status/log atomic=0. Игровая приёмка пройдена; результаты ниже.

## Проверенный порядок выполнения

1. CRenderDevice::on_idle вызывает FrameMove, который выполняет seqFrame. CGamePersistent::OnFrame вызывает coop_tick; обработка меню-клиента вызывает coop_world_snapshot.
2. В текущем device.cpp mt_csEnter удерживается главным потоком до FrameMove; отпускание для seqParallel/seqFrameMT находится после FrameMove, перед render. В конце кадра главный поток снова захватывает mt_csEnter, а при пропущенном secondary cycle выполняет fallback сам. Поэтому штатный secondary cycle не исполняется одновременно с этим вызовом snapshot. Это анализ конкретного call path, не новый универсальный mutex для любых будущих вызовов snapshot.
3. CPHWorld::Create регистрирует OnFrame через AddSeqFrame(this, mt): физика работает либо последовательно в seqFrame, либо в закрытом на этом участке seqFrameMT. Это не запрещает явный Step/physics-операцию из callback.
4. CALifeStorageManager::save(packet) сначала вызывает prepare_objects_for_save: ClientSend, ClientSave. В direct-connect Level::Send синхронно вызывает Server::OnMessage. Objects_net_Save вызывает net_Save каждого runtime объекта; CGameObject::net_Save последовательно пишет native save и CScriptBinder::save.
5. Затем save(name) вызывает Lua before_save (включая внешний .scoc), пишет native header/time/spawns/objects/registry и вызывает Lua after_save. CALifeObjectRegistry::save вызывает Spawn_Write/UPDATE_Write, фиксирует COI2 и рекурсивно обходит children. Проверка sequence до/после не охватывает произвольные неперехваченные изменения в этих callbacks и не доказывает согласованность трёх файлов.

Новые locks, отключение callbacks и запреты обычной симуляции не добавлены. Для следующего шага остаётся проверить конкретные binder/before_save/after_save выбранных объектов и обеспечить согласованность их записей с выбранными native-полями. Неперехваченные изменения и A→B→A, особенно позиции, серверных полей и неподдержанных родителей, нельзя считать безопасными только по одинаковым конечным значениям/sequence.

## Изменение поведения

CaptureBoundary хранит исходные Scope, sequence, указатели registry/level и номер кадра. После save требуется их точное совпадение, отсутствие journal failure и pending SelectedReady. До выбора sequence завершается ранее поставленная очередь Ready; новое создание во время save означает отказ, а не перенос начального base мимо незавершённого объекта.

Вход требует активного журнала текущего registry. Вложенный coop_world_snapshot отклоняется до очистки внешних данных. Обычная новая попытка очищает выходной Pair; при отказе после чтения файлов Pair снова очищается. Проверка относится к co-op snapshot, не ко всем возможным рекурсивным вызовам обычного ALife save из Lua.

Начальная CSB2 теперь обязательна для успешного snapshot: ошибка reader/codec, невозможность сформировать checkpoint либо исчерпание serial не позволяют выдать прежние три файла. CSB2 всё ещё локальная; protocol10 не меняется. Новая строка: coop capture boundary unchanged/baseline_required=1/baseline_valid/accepted/atomic=0. При смене boundary прежний счётчик save_rejected увеличивается. Эта проверка не объявляет MirrorReady/common_world=1.

## Проверки

Docs/test-b12.ps1: **193 journal + 147 checkpoint + 159 native capture + 248 baseline + 20 boundary = 767 PASS**, плюс два сценария бюджета. Компонент проверен на новой сессии с той же sequence, смене карты/epoch/registry/level/frame, сбросе/изменении sequence, failed, pending и пустом журнале. Source-order проверки подтверждают защиту от вложения до pair.clear, drain Ready до cut, проверку после save, обязательную baseline до публикации имени и очистку отказа. Это не выполнение всего native save в mock-среде; настоящий путь проверяется игровым входом.

Docs/test-b11.ps1 PASS: .graphify-build/b12-capture-boundary-b11-tests.txt. Исходники до правки: Backups/2026-11-18-131737-before-capture-boundary. Сборка: .graphify-build/b12-capture-boundary-build.txt. Lua не менялась.

## Приёмка

Чистый Кордон/host, рядом с живой или убитой точной dog_weak; клиент из меню. Проверить набор/InMap, status обеих сторон, leave/rejoin клиента, leave хоста. Вне сессии чистый save/load. В обоих входах ожидается capture boundary unchanged=1/baseline_valid=1/accepted=1, baseline CSB2 valid=1; atomic=0 ожидаемо. Отказы fault-сценариев проверены компонентом; не требуется менять Scope/мир вручную внутри callback в игре.

Полная сборка exit=0. Установлено во все три копии: SHA256 22CE3750F396B14875935B0493F76CA68DBC86F6C799E17E45668B6D998A2A24, bytes=26830336. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-18-131958-before-capture-boundary-install. Manifest: .graphify-build/b12-capture-boundary-installed.json. Игровая приёмка пройдена; результаты ниже.


## Приёмка 18 ноября, 13:22

Пользователь подтвердил весь запрошенный прогон. Логи Game (13:22:00, 416715 bytes) и Game copy (13:22:01, 553434 bytes): два capture boundary unchanged=1/baseline_required=1/baseline_valid=1/accepted=1/atomic=0. Оба baseline CSB2 valid=1, dogs=1/medkits=3/dead_dogs=1, 396 bytes. Host journal active=1/sequence=44/failed=0/save_rejected=0; client journal inactive/failed=0.

Оба входа: materialization online=planned=1509/applied=1. Client status bindings records=observed=26497/complete=1/common=live=1532/unavailable=0, materialization unresolved=0/failed=0. Две выгрузки mirror audit. Поиск FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/! coop — без совпадений. Одиночный save/load подтверждён пользователем. Подшаг принят; принятие не меняет atomic=0 и не завершает B1.2.2.
