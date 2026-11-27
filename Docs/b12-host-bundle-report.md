# B1.2.2 — manifest в настоящем host capture

19 ноября 2026. CWB1 подключён как обязательная локальная проверка host snapshot. Protocol=10/common_world=0/atomic=0. Игровая приёмка пройдена.

## Изменение

После успешной сборки native/Lua файлов, COI2 и CSB2 coop_world_snapshot вызывает coop_world_seal_bundle. Функция задаёт окончательный basename до расчёта manifest, затем capture/encode CWB1. Возврат Pair разрешён только при успехе. Отказ очищает Pair, manifest, bytes и valid; не отдаёт частично готовый комплект. Scope begin/end и новая попытка сбрасывают manifest. Временный cleanup после успешного снимка сохраняет manifest для диагностики, как уже сохранял CSB2; он не является сетевой очередью или удержанием journal tail.

Status и журнал попытки содержат coop bundle valid/bytes/snapshot/base/mode=local_only/atomic=0. У успешного host capture ожидается valid=1/bytes=114; на клиенте valid=0 допустимо, потому что CWB1/CSB2 ещё не передаются. Старый трёхфайловый протокол продолжает работать. Нет нового общего состояния, ACK, обхода mirror guards или утверждения атомарности.

## Проверки

Docs/test-b12.ps1: 1451 checks PASS (899 прежних +552 bundle), два сценария бюджета поз. Из coop_world.cpp извлекается настоящая coop_world_seal_bundle: проверены успех без заранее заданного basename, декодирование результата, отказ baseline_valid, неверное имя/null, несовпадающий checkpoint, отсутствующий файл, повреждённый CSB2, очистка после отказа и следующая успешная попытка. Проверяется расположение seal после baseline и до публикации, а также сброс Scope/new attempt. Полный coop_world_snapshot не исполняется native fixture; настоящий путь подтверждается последующей игровой приёмкой.

Docs/test-b11.ps1 PASS. Полная сборка exit=0. Исходник сохранён в Backups/2026-11-19-224345-before-host-bundle. Логи: .graphify-build/b12-host-bundle-tests.txt, b12-host-bundle-b11.txt, b12-host-bundle-build.txt.

## Далее

После приёмки реального комплекта подготовить версию wire с CWB1/CSB2 и проверкой на получателе. До авторитетного применения остаются проверка native/load roundtrip, явная точка импорта и политика physics; доставка bytes сама по себе не включает общий мир. B1.2.2 открыт. Диагностический join с загруженного уровня (B075) остаётся открытым: в проверке этого шага клиент входит из меню.

Установлено во все три копии: SHA256=57EB07FFD006CAC3BB4D07971BC7281E7DB45D4336C244C428348BE558C5B03A, bytes=26874880. Бэкап: E:\utor dwnlds\Anomaly\Backups\2026-11-19-224541-before-host-bundle-install. Manifest: .graphify-build/b12-host-bundle-installed.json.

## Приёмка 19 ноября, 22:47

Пользователь подтвердил полный прогон. Логи Game (22:47:56, 415214 bytes) и Game copy (22:47:57, 550217 bytes): два welcome, два применения materialization и две выгрузки клиента. Host bundle captured valid=1/bytes=114 для snapshot=1 и snapshot=2, base=0; оба boundary unchanged=1/baseline_valid=1/accepted=1. CSB2 medkits=3/dogs=0, 307 bytes. Возрастающий snapshot_id подтверждён реальным повторным входом.

Status первого capture: callbacks failures=0, writes attempts=0, fields objects=4/checks=1164/reads=4656/failed=0; journal failed=0/save_rejected=0. Отдельного status второго capture нет, его bundle/accepted строки присутствуют. Client bundle valid=0/bytes=0 ожидаем в protocol10; bindings records=observed=26485/complete=1/common=live=1516/unavailable=0, materialization applied=1/unresolved=0/failed=0. Оба применения плана online=planned=1492. FATAL ERROR/SCRIPT ERROR/stack trace/Lua error/connect failed в проверенных логах не найдены. Одиночный save/load подтверждён пользователем.

Подшаг принят. Следующий шаг — доставка CWB1/CSB2 и проверка получателем в новой версии протокола; общий импорт и atomic=1 ещё не включены, B1.2.2 открыт.