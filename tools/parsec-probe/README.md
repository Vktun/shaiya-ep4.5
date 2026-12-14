# EP4 resource probe — direct Parsec reuse

Uses the existing pinned MIT-licensed [Parsec submodule](https://github.com/matigramirez/Parsec/tree/e5cbc6d72367a4796bad080e4b34edf3c9cc96b8), copyright 2021 Matias G Ramirez. License remains in references/tools/Parsec/LICENSE. No upstream code is copied or rewritten: ProjectReference compiles the actual upstream parser. Preserve the upstream license when distributing any resulting binaries. This does not confer rights to game assets.

```sh
git submodule update --init references/tools/Parsec
dotnet build tools/parsec-probe/ParsecProbe.csproj -c Release -p:IncludeCsv=false
dotnet tools/parsec-probe/bin/Release/net10.0/ParsecProbe.dll ani /path/to/local.ANI
dotnet tools/parsec-probe/bin/Release/net10.0/ParsecProbe.dll mlt /path/to/local.MLT
dotnet tools/parsec-probe/bin/Release/net10.0/ParsecProbe.dll mon /path/to/local.MON
python3 tests/parsec_probe_smoke.py tools/parsec-probe/bin/Release/net10.0/ParsecProbe.dll
```

.NET 10 matches the pinned project target. Only initialize this licensed reference; no game assets are used by CI. The existing C++ build does not depend on this optional tool. Input is a locally authorized extracted file, not an archive path; existing ep45-client-assets read can extract to a new file. Input limits and layout preflight guard upstream count allocations. The probe supports legacy ANI, MLT and MO2 MON layouts only, explicitly passes Episode.EP4, rejects ANI_V2, reports raw bone or material indices, and verifies ANI and MO2 byte round-trip. MLT signature and indices are not interpreted as validated original runtime rules. Latin1 preserves byte values for inspection, not a claim about actual locale. No original files are modified. No rendering, animation playback or server behavior is changed.

Upstream README states tested episodes 5, 6 and 8; EP4 enum is not evidence of EP4.5 compatibility. Synthetic tests are independent fixture bytes; real EP4.5 samples and original behavior comparison remain required. Do not run against untrusted external assets or deploy as a network service.

MON uses the upstream `Mon`, `MonRecord`, `MonObject` and `MonEffect` APIs at the same pinned MIT revision. Reports record index (not a verified Monster.SData model ID), nine animation references, sound/effect references, mesh/texture pairs, height and bone/effect pairs. Rejects MO4 and unknown signatures in the EP4 diagnostic; no claim that every EP4.5 region uses MO2. Does not resolve paths or play animations. Synthetic fixture and malformed-input checks are included.

### Monster.SData and model-reference audit

`dotnet tools/parsec-probe/bin/Release/net10.0/ParsecProbe.dll monster /path/to/plain/Monster.SData` invokes the pinned upstream `Monster` and `MonsterRecord` classes; checks the 31-byte fixed record body, strict counts and byte round-trip. Encrypted files are deliberately rejected in this mode. No values are changed.

`python3 tools/parsec-probe/audit_models.py tools/parsec-probe/bin/Release/net10.0/ParsecProbe.dll Monster.SData monster.MON --index-base 1` checks the explicitly selected hypothesis `MON index = ModelId - index_base` (0 or 1). Nonzero exit means unresolved references or parser failure. This is an audit of a caller-supplied mapping, not a verified original rule; no automatic selection or Monster ID inference. Results do not prove that an in-range model is the correct one. Use only authorized local plaintext data.

### Item.SData and Skill.SData

Use `ParsecProbe.dll item /path/to/plain/Item.SData` and `ParsecProbe.dll skill /path/to/plain/Skill.SData`. The adapter directly calls pinned Parsec `Item`, `ItemGroup`, `ItemDefinition`, `Skill`, `SkillGroup`, `SkillDefinition`. The EP4 branch in upstream uses 81 fixed item bytes after two strings (16-bit ReqLuc, 8-bit Range, no EP6 suffix), and 116 fixed skill bytes after two strings (three records per group, no EP6 extra effect/ability fields). Preflight checks counts and lengths, rejects encrypted data, and requires exact byte round-trip. JSON is a selected diagnostic field projection, not an import or complete gameplay contract. Group indices and upstream derived SkillId are not independently verified original SQL IDs. Synthetic fixtures exercise offsets, empty item groups, multiple skill groups, and rejection of incompatible lengths. Real EP4.5 samples remain required.

### NpcQuest.SData and NpcSkill.SData

`ParsecProbe.dll npcquest /path/to/plain/NpcQuest.SData` reuses the upstream NPC, merchant, gatekeeper, quest, reward and item-link models. The EP4 preflight follows the pinned 13 NPC groups, 65536 item-link entries, three requirement/farm items and three reward records. JSON includes selected fields; linked indices remain raw. `ParsecProbe.dll npcskill /path/to/plain/NpcSkill.SData` uses the same pinned Skill reader (upstream NpcSkill tests use this for EP5/6), explicitly selecting EP4 as an unverified layout hypothesis. Both require exact byte round-trip; encrypted or malformed files fail. No quest or NPC runtime behavior is implemented. Synthetic tests do not prove original EP4.5 compatibility.

### svmap server map data

`ParsecProbe.dll svmap /path/to/local/0.svmap` uses upstream `Svmap`, `SvmapLadder`, `SvmapMonsterSpawnArea`, `SvmapMonsterSpawn`, `SvmapNpc`, `SvmapNpcPosition`, `SvmapPortal`, `SvmapSpawnArea`, and `SvmapNamedArea`. The adapter checks bounded dimensions/counts and exact byte round-trip; reports mask length, SHA256, set-bit count, ladders, monster IDs/counts, NPC placements, portal targets, spawn and named areas. The bit mask is documented by upstream as monster accessibility, not proven player collision; bit order, axis mapping, faction/portal ID semantics and live movement rules remain unverified. Map size must be divisible into whole mask bytes, cell size positive and at most map size, and existing 8 MiB input budget applies. These are diagnostic restrictions, not native rules. Tests use synthetic bytes only.

### Cross-resource world audit

Run `python3 tools/parsec-probe/audit_world.py path/to/ParsecProbe.dll --items Item.SData --npcquest NpcQuest.SData --catalog catalog.json --map 0 0.svmap --map 19 19.svmap`. The catalog is caller-supplied JSON such as `{"mobIds":[123],"mapIds":[0,19]}` from an authorized verified ID export, not Monster.SData row offsets. Map IDs are explicit and need not be inferred from filenames. Checks NPC type/id, merchant and quest items, item-to-quest links, NPC quest links, prior/next quest, positive-count kill/item requirements, monster spawn IDs, gate and portal target map IDs. Duplicate item/NPC/quest keys are reported. The item-link index interpretation uses the pinned upstream 256x256 loop. Zero optional prior/next quest and reward pairs and zero-count requirements are diagnostic skip conventions, not confirmed native sentinel rules. Map zero is checked. Quest start/end NPC semantics and skill IDs are explicitly not checked. Exit 0 means no findings in supplied scope, 1 means findings, 2 means input/probe failure. Never treat this as proof of complete original runtime compatibility or use it to modify data.

### EP4.5 reference map compatibility mode (authorization required)

The pinned Eternity MapDefinition loader has a different layout from the Parsec Svmap reader: ceil rather than floor mask length, door records rather than a CellSize field, grouped bind areas, and other-area attributes. Do not normalize these fields or automatically retry another layout. After obtaining permission and building the existing authorized reference target, use:

```sh
build/login-compat/ep45-map-check --references-json original/server/Data/Map.ini
python3 tools/parsec-probe/audit_world.py path/to/ParsecProbe.dll --items Item.SData --npcquest NpcQuest.SData --catalog catalog.json --reference-map-check build/login-compat/ep45-map-check --map-ini original/server/Data/Map.ini --authorized-reference
```

This mode reuses the already linked ServerMaps loader; it outputs numeric references from the actual configured map IDs (including aliases), not a second implementation of the file parser. Catalog IDs must exactly match configured IDs. It does not prepare live zones, validate trailing bytes or verify native behavior. The old --map mode remains diagnostic. Authorized C++ smoke now covers an 81x81 map with doors, monster/NPC records, portals and grouped bind areas. This reference-linked build and real original files still require local permission and testing. The default independent build does not link the reference. No third-party source or game resources are copied into the project.
