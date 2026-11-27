# Отчёт тестов коопа

> Исторический отчёт снятой реализации, до отката 12 ноября. Его PASS не относятся к текущему slice-a. Актуальные подтверждения: [multilocation-plan.md](multilocation-plan.md).

Дата: **2026-11-06 16:42**. Раннер: `Docs\coop-autotest.ps1`. Exe: `AnomalyDX11AVX.exe`, метка файла 16:25.

## Прогон

| Роль | Папка | PASS | FAIL | FATAL | DONE |
|---|---|---|---|---|---|
| host | `Game` | 19 | 0 | нет | да |
| client | `Game copy` | 22 | 0 | нет | да |
| client2 | `Game copy 2` | 19 | 1 | нет | да |

Единственный FAIL: client2 `proxy_hit_taken -- no proxy hit`. Удар по AI-прокси в этом прогоне одноразовый, его забрал первый клиент (`proxy_hit_taken` PASS).

### Закрыто логом

- E: `pvp_hit_taken` на обоих клиентах, `proxy_hit_taken` на первом
- F: `box_destroyed` / `box_break_seen` на обоих зеркалах
- C/K: `npc_killed`, `npc_death_seen`, `npc_loot_seen`; после `loading save 'coop - session'` хост и зеркало снова спавнят `[bandage6337]`
- I: `travel_authority_b`, порт 5448, возврат зеркалом на Кордон, `travel_b_in_registry`
- J: `disk_sent`, `disk_received` у обоих, `reload_kept_b_event`, загрузка именно `coop - session`
- H: `pda_seen` у обоих
- D: `inv_live` у обоих и повторный `MSG_INV` после reload

CSE-ragdoll не проверялся и остаётся blocked (B025).

## Как гонять

```
powershell -ExecutionPolicy Bypass -File "E:\utor dwnlds\Anomaly\Docs\coop-autotest.ps1"
```

В логе: `* coop_test: PASS|FAIL` и `* coop_test: DONE`.
