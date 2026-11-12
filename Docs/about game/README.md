# Актор в движке xray-monolith

Источник: дерево `Engine\xray-monolith`, ветка `all-in-one-vs2022-wpo`, коммит `c57fe5b9fab4fe0506659db03137c52d2500eb2f`. Это чистый движок. Описаны только символы, которые в нём открыты.

Порядок чтения:

1. [01-predstavlenie.md](01-predstavlenie.md) — где лежит актор: `CActor` и `CSE_ALifeCreatureActor`.
2. [02-pochemu-odin.md](02-pochemu-odin.md) — почему на графе один актор, и каких символов в этой версии нет.
3. [03-bloki.md](03-bloki.md) — A-Life, реестр, id, ИИ, PvP, инвентарь, смерть, переход, save/load, Lua.
4. [04-arhitektura.md](04-arhitektura.md) — архитектура кооператива, выведенная из этих правил.
5. [05-plan.md](05-plan.md) — порядок внедрения.
6. [06-riski.md](06-riski.md) — точки, где правила движка упираются во второго актора.
7. [07-prompt.md](07-prompt.md) — промпт, который можно скопировать разработчику целиком.

Проверено поиском по `Engine\xray-monolith\src` и по свободным скриптам `Engine\xray-monolith\gamedata\scripts`. Если символа нет, в тексте написано «не найдено в текущей версии движка».
