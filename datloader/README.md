# DatLoader

Substitui `.texture`/qualquer entrada dos DATs por arquivos soltos, **sem QuickBMS** e sem tocar nos DATs.
Uso: copie a pasta do mod (ex.: `CHARS/...`) para `<jogo>/DatLoader/` e `ADatLoader.dll` para `<jogo>/scripts/`. Apagar a pasta desfaz tudo.
A árvore é a mesma que o QuickBMS extrai; maiúsculas/minúsculas não importam. Tamanho pode diferir do original.

## Como funciona (verificado no jogo em 2026-12-18 com o mod Leia do Palácio de Jabba: as 10 texturas foram trocadas e aparecem certas)
- O jogo guarda os records dos DATs na RAM em little-endian, 16 bytes `{u64 off|flags, u32 stored, u32 size}` (região MEM_PRIVATE de ~128 MB), iguais ao record do `.hdr` em disco (big-endian). Flags nos 24 bits altos do `off`: `0x0a...` = Oodle, 0 = bruto (`stored==size`).
- Ao carregar, o plugin lê o record original de cada arquivo solto no `.hdr` de cada `*.DAT` (hash FNV-1a 64 de CAMINHO_MAIUSCULO com `\`, busca binária) e procura esses 16 bytes exatos na memória (ReadProcessMemory em blocos, só MEM_PRIVATE RW >= 256 KB). Troca por `{0x4000000000+k, len, len}` (bruto).
- `ReadFile`/`SetFilePointerEx` (MinHook) servem posições >= 0x4000000000 da memória (sync e overlapped). No jogo o engine leu em blocos de 36 KB, de forma síncrona.
- Tamanho diferente do original funciona (o mod Leia tem 131 KB contra 350 KB).
- Build: `x86_64-w64-mingw32-gcc -O2 -Wall -shared -Ibuild/minhook/include -o build/mods/ADatLoader.dll mods/dat-loader/DatLoader.c build/minhook/src/{buffer,hook,trampoline}.c build/minhook/src/hde/hde64.c`
- Teste offline: `tests/dat_loader/test_dat_loader.c` (wine, DAT falso em disco + records LE na heap): PASS; `tests/dat_loader/run_new_entries.sh` (resolvedor falso, caminhos novos): PASS.

## Caminhos de mod (2026-12-18)
- `AUDIO\STREAMS\...` sem `PC`: o loader tenta `AUDIO\PC\STREAMS\...` quando não há original (índice: 62 de 62 existem assim; log `alias AUDIO -> AUDIO\PC`).
- `ADDITIONALCONTENT\CP_*\...` (DLC): o `.hdr` de `CP_REBELS.DAT` tem o mesmo layout e hash (35 de 35 achados por script Python do mesmo algoritmo). O record original tem outro flag (`03`), sem problema porque o casamento é pelos 16 bytes.
- Como a varredura de RAM pode perder records que o jogo monta depois (DLC) ou passar de 256 arquivos, o desvio do resolvedor também sobrescreve o record de arquivos que **têm** original (`servido pelo resolvedor (RAM nao trocada)` no log).
- **Não testado no jogo**: áudio em stream e DLC. Teste offline: PASS.

## Limites conhecidos
- Só cobre entradas cujo record está em RAM quando o plugin carrega (a varredura leva ~2,4 s; arquivos de DLC `CP_*` com outro codec do `.hdr` são ignorados).
- Arquivo solto sem entrada igual no jogo (`sem record original em nenhum DAT`): desde 2026-12-18 há um desvio do resolvedor caminho->record (`exe+0x33f7ac0`, ver `docs/research/datloader-new-entries.md`) que devolve um record virtual e um DAT "doador". **Teste offline passa; não testado no jogo.** Log esperado: `resolvedor exe+33f7ac0 hook=0`, `doador de DAT ...`, `novo servido: <caminho>`.
- `DatLoader.diag` (opcional, na pasta do jogo) liga o diagnóstico de leituras; remova para o uso normal.
- Nunca varrer a memória do jogo por ponteiro direto (crashou na 1ª versão).
