# Server message catalogs

Set `Language` in `config/server.json` (Docker) or `config/server.local.json` (native). The default is `es`. Catalogs are loaded from `data/localization/<language>.json` at startup; absent keys use the English fallback supplied by the server.

Keep stable message keys and placeholders such as `{0}` and `{1}`. Do not translate internal `SKILL_*`, `US_*`, or item identifiers: the client uses them to resolve assets and rules.

The beta wire protocol uses Latin-1. Client interface text, item/skill names, quest resources, and graphics compatibility are configured separately in the original client installation.
