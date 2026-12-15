# Maverick Hub

Maverick Hub é um hub Android de recompilações estáticas da série Mega Man X (X1 a X6), com remaster opcional: widescreen real, 60/120 fps, MSU-1, filtros, HUD redesenhado e save no lugar de senha.

O jogo não é distribuído. O usuário fornece a própria ROM (X1–X3, SNES) ou a imagem de disco (X4–X6, PS1), e o código é gerado localmente a partir dela.

Contexto completo em `docs/context/projeto.md`. Instruções para IA em `docs/ai/instrucoes.md`. Como compilar e rodar: `docs/build.md`.

## Estrutura

```
mmx-hub/
  README.md
  CLAUDE.md                  ponteiro para docs/ai (lido automaticamente pelo Claude Code)
  .gitignore
  CMakeLists.txt, CMakePresets.json
  docs/
    build.md                 como compilar, rodar e gerar o código recompilado
    context/
      projeto.md             visão, escopo, arquitetura, licenças, fases
    ai/
      instrucoes.md          regras para a IA que trabalha no repositório
      estado-atual.md        onde paramos (atualizar a cada sessão)
  third_party/               dependências externas, como submódulos git
    snesrecomp/              sp00nznet/snesrecomp (MIT), traz o hardware do LakeSnes
    ares-cx4/                Cx4 do ares (ISC), para X2 e X3
  tests/                     testes do core (CTest)
  tools/
    recompiler/              profile -> autogen do snesrecomp -> games/*/gen (Python)
    rom-verify/              conferência de SHA-256 da ROM
  core/                      tudo que é comum aos jogos (o "hub")
    launcher/                seleção de jogo, ROMs, opções
    render/                  widescreen, filtros, overlay de HUD, interpolação 120 fps
    audio/                   mixer e MSU-1
    input/                   touch, gamepad, remapeamento
    save/                    save em arquivo no lugar de senha, save states
  backends/
    snes/                    runtime SNES (PPU, SPC700, DMA, Cx4)
    psx/                     runtime PS1 (fase 2)
  games/
    mmx1/
      config/                hash da ROM (rom.toml), regras da recompilação (recomp.toml)
      src/                   executável do jogo
      scripts/               entradas de controle reproduzíveis para testes
      hooks/                 widescreen, HUD, save, atalhos
      gen/                   C gerado a partir da ROM (nunca versionado)
    mmx2/
    mmx3/
    mmx4/
    mmx5/
    mmx6/
  platform/
    desktop/                 build de PC para desenvolver e depurar
    android/                 projeto Gradle + SDL2
  roms/                      ROMs locais do desenvolvedor (nunca versionado)
  deps/                      SDL2 e outros binários baixados (nunca versionado)
  scratch/                   saídas temporárias de testes (nunca versionado)
```
