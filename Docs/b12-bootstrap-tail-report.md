# B1.2.2 — курсор журнала на время bootstrap

20 ноября 2026. Подключён ограниченный курсор bootstrap к авторитетному журналу. Protocol=11, common_world=0, atomic=0, full_applied=0. Игровая приёмка подтверждена пользователем и логами 20 ноября, 01:43.

## Жизненный цикл

После получения корректного CWB1 и до WORLD_BEGIN хост закрепляет курсор для checkpoint выбранного bundle. Scope должен совпасть; base_sequence обязан равняться текущему journal.sequence. Более старый или будущий base отклоняется, тихого переноса границы нет. Повторное закрепление активного курсора запрещено.

Курсор остаётся активным во время передачи четырёх частей, ожидания/загрузки мира, выдачи персонажа и финального согласования реплик. Удаление временных snapshot-файлов/Pair не отменяет его. Проверка идёт после capture_ready/sample_poses до сетевого pump, при приёме кадра и перед успешным завершением входа. Если журнал отказал или вытеснил необходимую запись, соединение закрывается с `bootstrap journal tail lost; reconnect required`; хост остаётся в своей игре. Автоматический повторный снимок пока не включён.

Ограничения прежние: 4096 записей/4 MiB. Это не неограниченная блокировка удаления истории: существующий Journal при вытеснении помечает курсор Resnapshot. Так обеспечивается обнаружение потери нужного хвоста, а не гарантированный успех при любой длительности/нагрузке.

При обрыве/отмене reset_world снимает курсор; journal_end снимает его до очистки журнала. Токены Journal не переиспользуются между поколениями. Выгрузка временного мира сама по себе не снимает курсор авторитета.

Временно, до подключения catch-up, успешный диагностический InMap завершает курсор с `replayed=0`, без sent/ACK записей и без объявления MirrorReady. Сохранность хвоста подтверждена только до этой точки; после неё online-изменения по-прежнему не передаются. В B1.2.3 курсор должен перейти к доставке и применению, а не освобождаться здесь.

Логи: `coop bootstrap_tail pinned snapshot/base applied=0`, затем `released snapshot/base/head retained=0|1 replayed=0`. Retained=1 не означает, что клиент применил хвост.

## Проверки

B1.2: 1719 checks PASS + два сценария pose budget и source ordering/lifecycle. 40 новых checks реального BootstrapTail/Journal и извлечённых world wrappers: точная граница, старый base после переполнения, повторный pin, record/byte eviction, oversized record, journal failure, Scope mismatch, journal reset, поздняя отмена старого токена, лимит курсоров и повторное использование слота после release.

B0: 92 группы PASS. Новые случаи: потеря хвоста без входящих кадров, отказ pin до отправки снимка, освобождение при успешном входе. Существующий сценарий настоящей передачи проверяет сохранность курсора после WORLD_END/WORLD_LOADED. Session работает с shim журнала; реальные вытеснения проверены компонентом, а не ожиданием переполнения в игре.

B1.1 PASS. Логи `.graphify-build/bootstrap-tail-{tests,b0,b11,build}.txt`.
Source backup `Backups/2026-11-20-013649-before-bootstrap-tail`.

## Приёмка и дальше

Чистый Кордон/host рядом с dog_weak; клиент входит из меню, InMap/набор/status, leave/rejoin, leave хоста; вне сессии save/load. По логу проверить pin/release для двух различных snapshot/base, retained=1/replayed=0 и рост head при изменениях мира. Искусственно ждать переполнения в игре не требуется: ограниченный журнал проверен детерминированно.

Далее — интеграционная проверка cut/хвоста и доставка выбранных изменений с checkpoint/sequence, применением и ACK. Текущие partial journal события RegistryAdd/Remove/SelectedReady нельзя автоматически считать готовыми сетевыми Spawn/Destroy. Полная согласованность всех native/Lua callbacks ещё не доказана; B1.2.2 не закрывается только наличием курсора.


## Установка

Полная сборка exit=0; установлена 20 ноября, 01:40 в Game, Game copy, Game copy 2. SHA256 exe: `4F15A22FBB24036C14474D5E87C867FC3CC347406BF74E01AD38D7DA4B7268D4`.
Manifest `.graphify-build/b12-bootstrap-tail-installed.json`; backup `Backups/2026-11-20-014026-before-bootstrap-tail-install`. Приёмка ожидается.


## Приёмка 20 ноября, 01:43

Пользователь подтвердил полный прогон. Host/client логи: 417136/554507 bytes, LastWriteTime 01:43:45/01:43:46; копии и SHA256 в `.graphify-build/b12-bootstrap-tail-acceptance/`.

Первый checkpoint snapshot=1/base=163, pin соответствует bundle; release head=304/retained=1/replayed=0 (141 запись после base). Второй snapshot=2/base=677; release head=755/retained=1/replayed=0 (78 записей). Оба курсора живут до завершения входа и освобождаются перед welcome. Это подтверждает сохранность реально растущего хвоста, но не его доставку/применение.

Host boundary accepted=1/unchanged=1; оба CSB2 dogs=1/medkits=3/dead_dogs=0/396 bytes. Получатель verified=1 для соответствующих snapshot/base. Оба initial_scalars verified=1/rows=4/items=3/dead=0; initial_poses verified=1/roots=1/characters=1/shells=0. Bindings observed=expected 26177 и 26159, complete=1; materialization online=planned=1513/applied=1. Два welcome и две выгрузки mirror подтверждены.

Tail lost/initial restore failed/FATAL/SCRIPT ERROR/stack trace/Lua error/connect failed не обнаружены. Одиночный save/load подтверждён пользователем. Переполнение в игре не провоцировалось, его отказ проверен native/Winsock стендами.

Подшаг принят. Следом — интеграционная сверка cut/хвоста и доставка с sequence/checkpoint и последующим применением/ACK; курсор пока снимается без replay. B1.2.2 остаётся открыт, common_world=0/atomic=0/full_applied=0.
