# Maverick Hub

**Português** · [English](#english)

Maverick Hub é um hub de recompilações estáticas da série Mega Man X (X1 a X6), pensado para Android (portáteis como o Odin 2) e com build de PC para desenvolvimento. O código original do jogo vira C nativo; o que ainda não foi recompilado roda num emulador de hardware embutido, quadro a quadro, conferido contra a ROM original.

Por cima do jogo vem um remaster opcional. As melhorias começam desligadas, e o jogo original continua acessível. A exceção é a lentidão do console nas cenas cheias, que já vem retirada (`mmx1.slowdown = on` no arquivo de opções a devolve):

- uma chave no hub, Original ou Remaster, liga ou desliga de uma vez as melhorias recomendadas;
- widescreen real (o cenário e os objetos são preparados além dos 256 pixels da tela original);
- 120 fps por interpolação, em telas de 120 Hz;
- mods instalados pelo próprio app: traduções e hacks (.ips/.bps, ou .ppf/.xdelta no X4 e no X5) e, no X1 a X3, músicas MSU-1, fornecidas pelo usuário;
- cinco níveis de dificuldade, de "Muito fácil" a "Pesadelo Maverick";
- filtros (nítido, scanlines, CRT);
- hub com seleção de jogo e opções de cada jogo antes de jogar, em português, inglês e espanhol;
- roda de armas e sub-tanque sem pausar;
- salvamento automático no lugar da senha (ou do memory card), seis save states e rebobinar;
- carregamento rápido do X4 ao X6;
- no X6, um modo Corrigido que conserta problemas conhecidos do jogo, com uma opção para cada correção, e um modo Reforma, em teste, que refaz trechos injustos de oito fases, o Nightmare, o resgate dos Reploids e a vida de alguns chefes. O menu explica o antes e o agora de cada mudança;
- treino de chefes: escolha o chefe, a arma e, no X4 e no X5, o personagem, e vá direto para a luta;
- controles de toque, teclado e gamepad, com botões configuráveis e vibração.

O jogo não é distribuído. O usuário fornece a própria ROM (X1 a X3, SNES) ou imagem de disco (X4 a X6, PS1); o app confere o SHA-256. Nenhuma arte, música ou fonte da Capcom faz parte do repositório.

Situação: X1, X2 e X3 são jogáveis no Android e no desktop com as melhorias acima (o chip Cx4 do X2 e do X3 é emulado). O X4, o X5 e o X6 (PlayStation, sem precisar de BIOS) estão em desenvolvimento: já rodam com as melhorias, mas ninguém os jogou até o fim aqui e eles ainda não estão nos Releases. O X5 funciona também com o mod *Mega Man X5 Tweaks*, de acediez, que o usuário baixa à parte (`docs/context/mods.md`). O X6 tem widescreen, 120 fps, roda de armas, carregamento rápido e o modo Corrigido, em que os Reploids perdidos voltam quando a fase recomeça, dá para sair de qualquer fase e o X passa pelos laboratórios do Gate sem peça nem armadura; ainda não tem dificuldade, salvamento automático, treino de chefes nem vibração.

**O APK dos [Releases](../../releases/latest)** não leva nada derivado da ROM: nele o jogo roda no núcleo de SNES embutido, com todas as melhorias. O código recompilado é gerado da ROM, então não pode ser distribuído; ele é experimental, vem desligado por padrão e só existe em builds feitos por você, com a sua ROM (`docs/build.md`). ROMs aceitas: *Mega Man X (USA) (Rev 1)*, *Mega Man X2 (USA)* e *Mega Man X3 (USA)*, em `.sfc` ou `.smc`. Android 8 ou mais novo. Num build seu, o X4 usa *Mega Man X4 (USA)*; o X5, *Mega Man X5 (USA)*; e o X6, *Mega Man X6 (USA) (v1.1)*, em `.bin` (ou `.cue` com o `.bin`, no desktop), e neles o código recompilado já vem ligado.

Este projeto é feito com ajuda de IA (Claude Code). Detalhes em `docs/ai/estado-atual.md`.

Contexto completo em `docs/context/projeto.md`. Instruções para IA em `docs/ai/instrucoes.md`. Como compilar e rodar: `docs/build.md` (desktop) e `docs/android.md`.

Agradecimento a acediez, que fez o *Mega Man X5 Tweaks* e o *Mega Man X6 Tweaks*: a pesquisa que publicou serviu de base para as correções do X6.

## English

Maverick Hub is a hub of static recompilations of the Mega Man X series (X1 to X6), built for Android (handhelds such as the Odin 2), with a PC build for development. The game's original code is turned into native C; anything not yet recompiled runs on a built-in hardware emulator, checked frame by frame against the original ROM.

On top of the game comes an optional remaster. Enhancements start off, and the original game is always available. The one exception is the console's slowdown in busy scenes, which is already removed (`mmx1.slowdown = on` in the options file brings it back):

- one switch in the hub, Original or Remaster, turns the recommended enhancements on or off at once;
- true widescreen (scenery and objects are prepared beyond the original 256-pixel screen);
- 120 fps through interpolation, on 120 Hz displays;
- mods installed from the app itself: translations and hacks (.ips/.bps, or .ppf/.xdelta for X4 and X5) and, for X1 to X3, MSU-1 music, supplied by the user;
- five difficulty levels, from "Very easy" to "Maverick Nightmare";
- filters (sharp, scanlines, CRT);
- a hub to pick the game and set each game's options before playing, in Portuguese, English and Spanish;
- weapon wheel and sub-tanks without pausing;
- autosave in place of passwords (or the memory card), six save states and rewind;
- fast loading in X4 to X6;
- in X6, a Fixed mode that repairs known problems of the game, with one option per fix, and a Reform mode, being tested, that rebuilds unfair parts of eight stages, the Nightmare, the Reploid rescues and some bosses' life. The menu explains the before and now of each change;
- boss practice: pick the boss, the weapon and, in X4 and X5, the character, and go straight to the fight;
- touch, keyboard and gamepad controls, with configurable buttons and rumble.

The game is not distributed. Users supply their own ROM (X1 to X3, SNES) or disc image (X4 to X6, PS1); the app checks its SHA-256. No Capcom art, music or fonts are part of this repository.

Status: X1, X2 and X3 are playable on Android and desktop with the enhancements above (the Cx4 chip in X2 and X3 is emulated). X4, X5 and X6 (PlayStation, no BIOS needed) are in development: they already run with the enhancements, but nobody has played them to the end here and they are not in Releases yet. X5 also works with the *Mega Man X5 Tweaks* mod by acediez, which users download separately (`docs/context/mods.md`). X6 has widescreen, 120 fps, the weapon wheel, fast loading and the Fixed mode, where lost Reploids come back when the stage restarts, you can leave any stage, and X can get through Gate's labs without parts or armor; it does not have difficulty levels, autosave, boss practice or rumble yet.

**The APK in [Releases](../../releases/latest)** contains nothing derived from the ROM: it runs the game on the built-in SNES core, with every enhancement. Recompiled code is generated from the ROM, so it can't be distributed; it is experimental, off by default, and only exists in builds you make yourself with your own ROM (`docs/build.md`). Supported ROMs: *Mega Man X (USA) (Rev 1)*, *Mega Man X2 (USA)* and *Mega Man X3 (USA)*, as `.sfc` or `.smc`. Android 8 or newer. In a build of your own, X4 takes *Mega Man X4 (USA)*, X5 takes *Mega Man X5 (USA)* and X6 takes *Mega Man X6 (USA) (v1.1)*, as `.bin` (or `.cue` with its `.bin`, on desktop), and there the recompiled code is on by default.

This project is made with the help of AI (Claude Code). Documentation is in Portuguese (`docs/`).

Thanks to acediez, who made *Mega Man X5 Tweaks* and *Mega Man X6 Tweaks*: the X6 fixes build on the research they published.

## Estrutura / Layout

```
mmx-hub/
  CMakeLists.txt, CMakePresets.json
  docs/
    build.md                 compilar, rodar, opções e ferramentas de teste
    android.md               build e testes no Android
    context/                 visão do projeto, plano da V1, estudos do X1 ao X6
    ai/                      regras e estado atual para a IA que trabalha no repositório
  third_party/               snesrecomp (MIT, submódulo, traz o LakeSnes) e licenças
  tests/                     testes do core (CTest) e testes de hardware do PlayStation (psx/)
  tools/
    recompiler/              SNES: profile -> autogen do snesrecomp -> games/*/gen; PlayStation: psx_recomp.py (Python)
    psx-run/                 roda um disco de PlayStation sem janela, para testes
    rom-verify/              conferência de SHA-256 da ROM
    art/                     arte própria do projeto (ícone do app)
  core/                      tudo que é comum aos jogos (o "hub")
    host/                    janela, GL, ritmo de quadros, integração com Android
    video/                   filtros, fontes, camadas de cima
    audio/                   saída de áudio, reamostragem e MSU-1
    input/                   teclado, gamepad e toque
    options/                 arquivo de opções
    ui/                      hub, menu de opções, tema visual, painel de desempenho
    launcher/                conferência de ROM
    fiber/                   fibers para o escalonador de tarefas do jogo
  backends/
    snes/                    laço do programa (app/), quadro do SNES, ganchos de PC, Cx4, fork do PPU do LakeSnes (widescreen, 120 fps)
    psx/                     console PlayStation próprio, com BIOS em alto nível, e o laço do programa (app/)
  games/
    main.c                   o programa: lista de jogos do hub
    common/                  melhorias comuns aos jogos de mesmo motor: mmx_* (X1 a X3) e xps_* (X4 e X5)
    mmx1/ a mmx6/
      config/                hash da ROM ou do disco (rom.toml), regras da recompilação (recomp.toml)
      src/                   módulo do jogo: endereços, tabelas e o que é só dele
      scripts/               entradas de controle reproduzíveis para testes
      gen/                   C gerado a partir da ROM (nunca versionado)
  platform/
    android/                 projeto Gradle + SDL2
  roms/                      ROMs locais (nunca versionado)
  scratch/                   saídas temporárias de testes (nunca versionado)
```

## Licença / License

O código do Maverick Hub é MIT (arquivo `LICENSE`). O código de terceiros mantém a própria licença (`third_party/NOTICES.md`). Mega Man X é marca da Capcom; este projeto não tem ligação com ela e não distribui nada do jogo.

Maverick Hub's code is MIT licensed (see `LICENSE`). Third-party code keeps its own license (`third_party/NOTICES.md`). Mega Man X is a Capcom trademark; this project is not affiliated with Capcom and distributes no game content.
