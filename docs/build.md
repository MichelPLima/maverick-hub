# Build no desktop (Windows)

O build do Android está em docs/android.md.

## Pré-requisitos

- Ferramentas de Build do Visual Studio 2022, com o compilador C/C++ (MSVC)
- CMake 3.20 ou mais novo
- Python 3 (para as ferramentas de recompilação)
- git

## 1. Submódulos

```
git submodule update --init --recursive
```

Isso baixa o `third_party/snesrecomp` e, dentro dele, o LakeSnes.

## 2. SDL2

O pacote de desenvolvimento do SDL2 para Visual C++ fica em `deps/`, que está fora do git. O preset espera a versão 2.32.10:

```
mkdir deps\download
gh release download release-2.32.10 -R libsdl-org/SDL -p SDL2-devel-2.32.10-VC.zip -D deps\download
```

Depois extraia o zip dentro de `deps/`, de modo que exista `deps/SDL2-2.32.10/cmake/sdl2-config.cmake`.

SHA-256 do zip conferido em 14/12/2026: `af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e`.

## 3. Compilar e testar

```
cmake --preset windows-msvc
cmake --build --preset windows-debug      (ou windows-release)
ctest --preset windows-debug
```

Os testes `rom_mmx1` a `rom_mmx6` só são registrados se a ROM de cada jogo estiver em `roms/` (do X4 ao X6, o `.cue` com o `.bin` ao lado).

## 4. Rodar

Um programa só, `maverick-hub.exe`, roda todos os jogos (até 24/12/2026 ele se chamava `mmx1.exe` e só tinha o X1):

```
build\windows-msvc\Release\maverick-hub.exe "roms\Mega Man X (USA) (Rev 1).sfc"
build\windows-msvc\Release\maverick-hub.exe "roms\Mega Man X2 (USA).sfc"
build\windows-msvc\Release\maverick-hub.exe "roms\Mega Man X3 (USA).sfc"
build\windows-msvc\Release\maverick-hub.exe "roms\Mega Man X4 (USA).cue"
build\windows-msvc\Release\maverick-hub.exe "roms\Mega Man X5 (USA).cue"
```

O jogo é descoberto pelo SHA-256 da ROM, conferido contra os `games/*/config/rom.toml`; `--game mmx1` a `mmx6` escolhe sem depender dela. Do X4 ao X6 serve o `.cue` ou o `.bin`. Sem o caminho da ROM (e sem `--headless`), abre o hub: a ROM pode ser arrastada para a janela e fica guardada nas opções.

A janela, o vídeo, o áudio e a entrada são do core do hub (core/host, core/video, core/audio, core/input); o snesrecomp roda sempre headless por baixo. No hub, Tab (Y no controle, ou a engrenagem de cada jogo no toque) abre as opções do jogo antes de jogar. No jogo: Esc ou F1 abre o menu de opções (pausa), F2 troca o filtro, F3 a proporção, F11 tela cheia, F12 grava uma captura na pasta de dados do usuário, F5 salva o estado e F8 carrega (no último lugar usado; o menu mostra os seis). Com as opções ligadas: segurar R (L2 no controle) rebobina; as teclas de 0 a 9 trocam de arma, T usa o sub-tanque e o analógico direito abre a roda de armas. No hub, M (X no controle) troca entre Original e Remaster.

### Opções (maverick-hub.cfg)

O arquivo fica na pasta de dados do usuário (`%APPDATA%\maverick-hub\maverick-hub.cfg` no Windows; na primeira vez, o `%APPDATA%\mmx-hub\mmx-hub.cfg` do nome antigo é copiado para lá) e é gravado pelo menu a cada mudança. `--options arquivo` usa outro arquivo; `--set chave=valor` muda uma opção só nesta execução (pode repetir, não grava). Toda melhoria vem desligada, menos uma: os três jogos do SNES rodam sem a lentidão do console (ver `mmx1.slowdown`).

As opções `mmx1.*` da tabela valem para os outros jogos com o nome deles no começo (`mmx2.widescreen`, `mmx3.difficulty`...). As opções são as mesmas nos três jogos do SNES; o que muda do X4 ao X6 está logo depois da tabela. As faixas do MSU-1 no X2 e no X3 são a música $XX − $11 (de $12 a $31).

| Chave | Valores (padrão primeiro) | O que faz |
|---|---|---|
| `video.filter` | nearest, sharp, scanlines, crt, smooth | filtro da imagem; smooth (Suavizado) transforma os degraus de pixel em diagonais de 45 graus, com a regra descrita em `k_fs_smooth` (core/video/video.c) |
| `video.aspect` | square, tv, stretch | pixel quadrado, TV 4:3 ou esticar |
| `video.color` | original, tv, vivid | ajuste de cor da imagem do jogo, em todos os filtros: TV (meios-tons mais escuros, como numa TV de tubo) e Vivo (saturação e contraste maiores); menu Vídeo > Cores |
| `video.integer_scale` | off, on | escala inteira |
| `video.crt_curvature` | off, on | curvatura no filtro CRT |
| `video.fullscreen` | off, on | tela cheia |
| `video.vsync` | on, off | vsync |
| `video.window_width`, `video.window_height` | 1024 x 896 | tamanho inicial da janela (16:9 com widescreen) |
| `video.interpolation` | off, on | 120 fps (só em tela de 100 Hz ou mais, ou sem vsync) |
| `audio.volume` | 100 (0-100) | volume geral |
| `audio.latency_ms` | 64 | latência do áudio |
| `mmx1.widescreen` | off, on | widescreen |
| `mmx1.widescreen.extra` | (pela janela) | pixels a mais de cada lado, até 96; sem janela, 64 |
| `mmx1.widescreen.bars` | on, off | tarja preta na margem além dos limites da câmera da sala |
| `mmx1.widescreen.hud` | edge, center | barras da HUD original nas bordas da tela larga (como na 4:3) ou onde o jogo põe |
| `mmx1.widescreen.items` | on, off | itens da fase que faltam pegar (coração, sub-tanque, armadura) na margem direita; menu Melhorias > Itens da fase |
| `ui.language` | auto, pt, en, es | idioma do hub e dos menus (auto: o do sistema; fora dos três, inglês) |
| `mmx1.slowdown` | off, on | on devolve a lentidão do console nas cenas cheias; off (padrão) deixa a CPU emulada 3x mais rápida em relação à PPU (ver `docs/context/mmx1-lentidao.md`). Fora do menu, só aqui ou com `--set`. Sem janela (`--headless`) o padrão é on, para comparar com a ROM e repetir os trajetos gravados. A chave antiga `mmx1.overclock` é ignorada |
| `video.sprite_unlimited` | off, on | a PPU desenha todos os sprites de cada linha, sem o limite de 32 sprites e 34 tiles; o jogo lê as mesmas flags de excesso ($213E); menu Melhorias > Sprites sem limite |
| `mmx1.autosave` | off, on | salvamento automático do progresso (o que a senha guarda) ao pegar um item e ao vencer um chefe, com um disquete no canto da tela; o menu "Carregar jogo salvo" volta à seleção de fases com ele, e ao abrir o jogo com um salvamento ele pergunta se carrega (ver `docs/context/mmx1-salvamento.md`); menu Melhorias > Salvamento automático |
| `mmx1.visual.glow` | off, soft, normal, strong | brilho dos tiros do X: halo com a cor do tiro e rastro curto, só na imagem (ver `docs/context/mmx1-brilho.md`); menu Aprimoramentos visuais > Brilho dos tiros |
| `mmx1.visual.glow_world` | off, on | brilho também nos tiros dos inimigos, nas explosões e nos itens; menu Aprimoramentos visuais > Brilho dos inimigos |
| `mmx1.visual.charge_aura` | off, on | aura em volta do X na cor da carga, enquanto o tiro carrega; menu Aprimoramentos visuais > Aura da carga |
| `mmx1.visual.dash_trail` | off, on | imagens do X que ficam para trás no dash; menu Aprimoramentos visuais > Rastro do dash |
| `mmx1.visual.scene_light` | off, on | tiros, carga e explosões iluminam o cenário em volta; menu Aprimoramentos visuais > Luz no cenário |
| `mmx1.visual.glow_scenery` | off, on | lava, fios e luzes do cenário brilham (catálogo por fase em `games/<jogo>/src/<jogo>_scenery.c`, ver `docs/context/mmx1-brilho.md`); menu Aprimoramentos visuais > Cenário que brilha |
| `mmx1.visual.depth` | off, on | o fundo distante (BG2) fica desfocado, menos saturado e enevoado na cor média dele; menu Aprimoramentos visuais > Profundidade |
| `mmx1.visual.x_shadow` | off, on | tiros, carga e explosões perto do X projetam a sombra dele no terreno próximo (BG1 e BG3), do lado oposto à luz; menu Aprimoramentos visuais > Sombra do X |
| `mmx1.difficulty` | very_easy, easy, normal, hard, nightmare | dificuldade (ver `docs/context/mmx1-dificuldade.md`) |
| `mmx1.mods.music` | off, msu1, `<id do mod>` | pacote MSU-1 (Mods > Músicas; ver `docs/context/mods.md`) |
| `mmx1.mods.patch` | off, `<id do mod>` | tradução ou hack .ips/.bps (Mods > Tradução), aplicada ao abrir o jogo |
| `mmx1.mods.dir` | `<dados do usuário>/mods/mmx1` | pasta de mods (testes) |
| `mmx1.msu1` | off, on | jeito antigo de ligar o MSU-1 (pasta msu1/mmx1); vale só sem `mmx1.mods.music` |
| `mmx1.msu1.dir` | `<dados do usuário>/msu1/mmx1` | pasta das faixas do jeito antigo |
| `mmx1.msu1.prefix` | (descoberto) | arquivos `<prefixo>-<n>.pcm` na pasta antiga |
| `mmx1.msu1.volume` | 80 | volume das faixas |
| `mmx1.msu1.track.XX` | $XX − $10 (de $11 a $30) | faixa da música $XX do jogo; 0 deixa a música no SPC |
| `mmx1.weapon_wheel` | off, on | roda de armas e sub-tanque sem pausar (ver `docs/context/roda-de-armas.md`); menu Melhorias > Roda de armas |
| `mmx1.state_slot` | 1 (1-6) | lugar do F5 e do F8: o último usado |
| `mmx1.training.boss`, `.weapon`, `.gear` | | última escolha do treino de chefes (nomes do chefe e da arma; full ou none) e, em `mmx1.training.best.<n>`, o recorde de cada chefe em quadros (ver `docs/context/treino-de-chefes.md`) |
| `game.rewind` | off, on | rebobinar segurando um botão (ver `docs/context/mmx1-salvamento.md`); menu Geral > Rebobinar |
| `input.kb.<BOTÃO>`, `input.pad.<BOTÃO>` | | teclas e botões (B Y SELECT START UP DOWN LEFT RIGHT A X L R REWIND); menu Controle > Botões |
| `input.rumble` | off, on | vibração no dano, na morte, no tiro carregado e nas explosões; menu Controle > Vibração |
| `custom.*` | | as escolhas do modo Personalizado, guardadas ao trocar para Original ou Remaster (ver `docs/context/modo-e-controles.md`) |
| `input.touch` | auto, on, off | controle na tela (auto: aparece no Android ou depois de um toque; some com controle ou teclado; off: some só do jogo, o hub e os menus seguem com o toque) |
| `video.perf_hud` | on, off | painel de desempenho: quadros do jogo por segundo, imagens diferentes por segundo (120 com o 120 fps funcionando), tempo da emulação, taxa da tela |
| `rom.mmx1` a `rom.mmx6` | | caminho da ROM ou do disco escolhido no hub |

No X4 e no X5 (`mmx4.*`, `mmx5.*`):

- Iguais às do SNES: `widescreen` (com `.extra`, `.bars` e `.hud`), `difficulty`, `autosave`, `weapon_wheel`, `visual.glow`, `.glow_world`, `.charge_aura`, `.scene_light`, `.glow_scenery`, `.depth` e `.x_shadow`, `mods.patch` (.ppf ou .xdelta) e `mods.dir`, `state_slot` e `training.*`, que ganha `.character` (x ou zero).
- Só deles: `fast_load` (off, on) adianta os quadros das telas de carga; menu Melhorias.
- Não existem neles: `widescreen.items`, `visual.dash_trail`, `slowdown`, `mods.music`, `msu1` e `video.sprite_unlimited`, que são do SNES.
- No X6 existem `widescreen` (com `.bars` e `.hud`), `fast_load`, `weapon_wheel`, `mods.*` e `state_slot`; ainda não há `difficulty`, `autosave`, `visual.*`, `training.*` nem vibração. Só dele:
  - `mmx6.mode` (original, fixed): o modo Corrigido, no menu Jogo > Modo de jogo;
  - `mmx6.fix.<nome>` (off, on): cada correção desse modo. Os nomes e o que cada uma faz estão em `docs/context/mmx6-motor.md`. Todas começam ligadas, menos `shield` e `title`, e nenhuma vale no modo original.
- `input.kb.*` e `input.pad.*` têm também L2 e R2. Os outros botões usam os nomes do SNES pela posição: B é ✕, A é ○, Y é □ e X é △ (ver `docs/context/modo-e-controles.md`).

Opções:

- `--game mmx1|mmx2|mmx3|mmx4|mmx5|mmx6`: escolhe o jogo (sem ela, a ROM diz qual é).
- `--headless`: roda sem janela e sem áudio.
- `--profile N`: ao sair, lista as N rotinas mais chamadas.
- `--recomp off|validate|on`: escolhe o uso do código gerado (ver abaixo).
- `--fibers off|on`: com `on`, as rotinas geradas rodam em fibers e as que cedem a vez ao escalonador de tarefas também são usadas (ver docs/context/mmx1-escalonador.md). Só com `--recomp on`.
- `--compare N`: confere cada quadro contra a ROM original rodada a partir do mesmo estado e detalha até N quadros divergentes. Com N negativo, para no primeiro. `MMX_CMP_IGNORE="7E0100-7E02FF"` ignora endereços de WRAM. `MMX_CMP_DUMP="1776,3356"` grava a WRAM dos dois lados nesses quadros.
- `--recomp-only arquivo`: usa só as rotinas listadas (um endereço por linha).
- `--pad arquivo`: controle por script lido do arquivo, sem limite de passos (o `SNESRECOMP_PAD_SCRIPT` do snesrecomp para em 256). A sintaxe é a mesma, com `#` para comentários e quebras de linha entre os passos. Os trajetos prontos ficam em `games/mmx1/scripts/pads/` (ver abaixo).
- `--exit-frame N`: sai ao fim do quadro N, contado do boot, mesmo com `--load-state`.
- `--save-state N:arquivo`: salva o estado da máquina (save state do LakeSnes) ao fim do quadro N. Pode repetir. Não vale com `--fibers on`, porque as tarefas suspensas em fibers não entram no save state. Faça os estados com `--recomp off`.
- `--load-state N:arquivo`: começa do estado salvo no quadro N. A contagem do `--pad`, do `--save-state` e do `--exit-frame` continua do N, então o mesmo pad serve com e sem o estado.
- `--shot N:arquivo.png`: grava a imagem do jogo no quadro N (com widescreen, a imagem larga).
- `--window-shot N:arquivo.png`: grava a janela inteira no quadro N, com filtro, HUD e menu.
- `--interp-shot N:arquivo.png`: grava o quadro intermediário do 120 fps entre N-1 e N (funciona headless).
- `--perf`: a cada 600 quadros, escreve o tempo médio da emulação, do quadro do meio (120 fps), da espera na troca de buffers e do quadro inteiro.
- `--option-at "quadro:chave=valor[,...]"` (ou `MMX_OPTION_AT`): muda uma opção no quadro dado, pelo mesmo caminho do menu, só nesta execução (não grava no arquivo de opções do usuário; até 17/12/2026 gravava). Cada item leva o próprio quadro: `5600:a=off,5600:b=off`. Testes de ligar e desligar no meio do jogo; funciona no Android pelos argumentos do `am start`.
- `--options arquivo` e `--set chave=valor`: ver "Opções".

Do X4 ao X6 valem `--headless`, `--pad` (com os nomes dos botões do PlayStation: CROSS, CIRCLE, SQUARE, TRIANGLE, L1, L2, R1, R2...), `--exit-frame`, `--save-state`, `--load-state`, `--shot`, `--window-shot`, `--interp-shot`, `--perf`, `--option-at`, `--options` e `--set`. O código recompilado já vem ligado; `--recomp off` usa o interpretador. `--fibers`, `--profile`, `--compare` e `--recomp-only` são do SNES: a comparação deles é feita pelo `psx-run` (seção 6).

Variáveis de depuração (os endereços dos exemplos são do X1; os dos outros estão em docs/context/mmx2-motor.md, mmx3-motor.md, mmx4-motor.md, mmx5-motor.md e mmx6-motor.md). Do X4 ao X6 valem `MMX_RAM_POKE` e `MMX_RAM_HOLD` (endereço na RAM do PlayStation, em hexa), `MMX_STATE_AT`, `MMX_STATE_DIR`, `MMX_SAVE_PATH`, `MMX_REWIND_AT`, `MMX_WHEEL_*`, `MMX_TRAINING` e `MMX_TRAINING_SHOT`, `MMX_RUMBLE_TRACE`, `MMX_TO_HUB_AT` e as do hub e do menu:

- `MMX_SOUND_TRACE=1`: lista os comandos da fila de som e as trocas de música ($7EFFFD).
- `MMX_VOICE_TRACE=1`: amostra, ganho e volume de cada voz do DSP por quadro.
- `MMX_SOUND_INJECT="quadro:cmd:param,..."`: põe comandos na fila de som.
- `MMX_RAM_DUMP="N:pasta"`: grava WRAM (128 KiB), OAM (512) e a tabela alta do OAM (32) a cada N quadros.
- `MMX_RAM_POKE="quadro:endereço:valor,..."`: escreve bytes na WRAM depois do quadro (hexa).
- `MMX_ROM_POKE="BBAAAA:valor,..."`: troca bytes da ROM carregada, só na memória (endereço LoROM em hexa). Serve para mudar um ponto de retorno e entrar em qualquer lugar da fase.
- `MMX_PPU_INFO=quadro`: mostra o modo e os registradores dos planos de fundo e dos sprites. Com `MMX_PPU_DUMP=arquivo`, grava nesse quadro a VRAM, a CGRAM, o OAM e o OAM alto, crus. Com a luz no cenário ou o cenário que brilha ligados, grava também `arquivo.maps`: largura e altura (16 bits cada), o mapa das camadas da imagem (0 fundo, 1 a 4 BG1 a BG4, mais 0x40 nos tiles com prioridade, 0x80 | entrada do OAM, 5 tarja) e o índice da CGRAM de cada pixel.
- `MMX_AUDIO_CAPTURE=arquivo.wav`: no headless, grava o áudio mixado.
- `MMX_HUB_TEST=arquivo.png` e `MMX_MENU_TEST=1`: capturas do hub e do menu para testes (`MMX_MENU_TEST=N` põe o cursor no item N do menu do jogo; negativo conta do fim). `MMX_HUB_OPTIONS_TEST=N` abre as opções do jogo no hub com o cursor no item N; `MMX_HUB_NOTICE="texto"` põe um recado no rodapé delas.
- `MMX_HUB_AUTOPLAY=N`: o hub começa o jogo sozinho N vezes (com a ROM já guardada nas opções); `MMX_TO_HUB_AT=quadro` faz "Voltar ao hub" nesse quadro. Juntos testam a ida e a volta. `MMX_HUB_SELECT="0,1"` escolhe o jogo de cada visita (0 é o X1, 1 o X2, 2 o X3, 3 o X4, 4 o X5).
- `MMX_OVERCLOCK=N`: com a lentidão desligada (`mmx1.slowdown = off`), troca o fator do overclock (testes).
- Trajetos gravados em janela: passe `--set mmx1.slowdown=on`. Sem isso as telas carregam mais cedo e o trajeto se perde.
- `MMX_SAVE_PATH=arquivo` e `MMX_STATE_DIR=pasta/`: lugar do salvamento automático e do save state (testes). Em headless, sem elas, os dois ficam desligados, para não mexer nos do usuário. `MMX_SAVE_LOAD=1` (headless) carrega o salvamento no boot. `MMX_STATE_AT="s:N,l:M,g:K"` salva o estado depois do quadro N, carrega depois do M e carrega o jogo salvo depois do K.
- `MMX_RAM_HOLD="endereço:valor,..."`: escreve os bytes na WRAM depois de cada quadro (vida infinita para testes de trajeto: `0BCF:10`). Com `MMX_RAM_HOLD_UNTIL=N`, só até o quadro N.
- `MMX_PC_TRACE="BBAAAA,..."`: escreve no stderr o quadro, o PC e A, X e Y cada vez que a CPU emulada passa por um desses endereços (só o que roda no interpretador; com `--recomp on` a rotina precisa estar excluída).
- `MMX_SPRITE_LOG=1`: escreve os quadros em que alguma linha passou de 32 sprites ou 34 tiles (as flags de $213E), onde o limite da PPU apaga sprites.
- `MMX_MOTION_OFF=1`: o quadro do meio do 120 fps volta a casar os sprites só pelo desenho, sem o movimento dado pelo jogo (docs/context/mmx1-120fps.md).
- `MMX_GLOW_OBJS="1428-1628,1928-1D08:02"`: com o brilho dos tiros ligado, faz brilhar só os objetos dessas faixas de endereço (com `:tipo`, só os de +$0A igual), para descobrir o que é cada fila. `MMX_GLOW_LOG=1` escreve no stderr cada objeto desenhado por $80D6A7 (endereço, tipo e +$0B); junto com `MMX_PC_TRACE=80D6A7` dá o quadro.
- `MMX_REVEAL_LOG=1`: com a luz no cenário ligada, escreve no stderr cada imagem em que o escuro por subtração de cor é revelado pela luz (fase, cor fixa, camadas: fundo e BG1 a BG4). Só com janela (a luz roda na apresentação). `MMX_PPU_INFO` também mostra a matemática de cor e as janelas da PPU.
- `MMX_ACTIONS="N:nome,..."`: a N-ésima volta do laço recebe uma ação de menu (up, down, left, right, accept, back, menu, options, profile, save, load, quit); `tecla.Nome` aperta uma tecla (nome da SDL). Conta desde a abertura, no hub e no jogo. Só com janela.
- `MMX_MENU_SHOT="N:arquivo.png"`: captura a janela na N-ésima volta com o menu aberto e sai. `MMX_HUB_TEST_AT=N`: a captura do `MMX_HUB_TEST` espera N voltas do hub.
- `MMX_REWIND_AT="a-b,..."`: segura o rebobinar nas voltas a a b (com `game.rewind=on`). `MMX_STATE_AT` aceita o lugar no fim: `s:N:lugar`.
- `MMX_WHEEL_STICK="quadro-quadro:x:y,..."` e `MMX_WHEEL_AT="quadro:vaga,..."`: roda de armas pelo analógico e pelos atalhos (100 = sub-tanque).
- `MMX_CARD=arquivo` (X4 a X6): lugar do memory card.
- `MMX_TRAINING="quadro:chefe:arma:full|none"` (no X4 e no X5, com `:X` ou `:Zero` no fim): começa o treino nesse quadro; `MMX_TRAINING_SHOT=arquivo.png` captura a tela de preparação.
- `MMX_RUMBLE_TRACE=1`: escreve cada vibração pedida.
- `MMX_RAM_WATCH="D1,1F7A,..."`: escreve cada mudança desses bytes da WRAM e o PC de quem escreveu (deixa a emulação mais lenta).
- `MMX_OBJ_TRACE=arquivo`: registra o nascimento e o fim dos objetos (posição em relação à câmera e id) e as mudanças de vida do X (`vidaX`) e dos inimigos (`vidaI`).

Senhas: `python -I games/mmx1/scripts/password_pad.py 844121764423` gera o trajeto que digita a senha (as instruções estão no começo do script). 8441 2176 4423 leva à seleção de fases com os oito chefes vencidos.

### Trajetos (games/mmx1/scripts/pads)

| Pad | Até o quadro | O que cobre |
|---|---|---|
| `intro.pad` | 9000 | boot, título, GAME START e fase de introdução; o X morre perto do quadro 5800 e volta ao começo da fase |
| `menus.pad` | 4600 | OPTION MODE (teclas, som, BGM, S.E.), volta ao título, PASS WORD com uma senha inválida |
| `attract.pad` | 18500 | sem entrada: abertura, título e as duas demos do modo de atração (fase interna e mina do Armored Armadillo, com a tela de armas) |
| `stage1.pad` a `stage8.pad` | 7540 | senha sem chefes vencidos, seleção de fases (pronta no 3114) e o começo de cada fase de chefe, andando para a direita com pulo, tiro e dash; o número é o valor de $1E65 (1 Launch Octopus, 8 Chill Penguin). Gerados por `games/mmx1/scripts/stage_pads.py` |

### Trajetos do X2 (games/mmx2/scripts/pads)

| Pad | Até o quadro | O que cobre |
|---|---|---|
| `intro.pad` | 9000 | boot, título, GAME START e o começo da fase de introdução |
| `menus.pad` | 4000 | OPTION MODE (troca as teclas), volta ao título, PASS WORD com uma senha inválida |
| `attract.pad` | 18000 | sem entrada: abertura, título e demonstrações |
| `sponge.pad`, `moth.pad`, `stag.pad`, `centipede.pad`, `ostrich.pad`, `crab.pad`, `gator.pad`, `snail.pad` | 5000 | senha sem chefes vencidos, seleção de fases (pronta no 2450) e o começo da fase |
| `hunter1.pad` | 5000 | o mesmo com os oito chefes vencidos: primeira fase dos X-Hunters |

Gerados por `games/mmx2/scripts/stage_pads.py`; as senhas, por `games/mmx2/scripts/password_pad.py`.

### Trajetos do X3 (games/mmx3/scripts/pads)

| Pad | Até o quadro | O que cobre |
|---|---|---|
| `intro.pad` | 8000 | boot, título, GAME START, a conversa com o Zero e o começo da fase de introdução |
| `menus.pad` | 3600 | OPTION MODE (troca as teclas), volta ao título, PASS WORD com uma senha inválida |
| `attract.pad` | 18000 | sem entrada: abertura, título e demonstrações |
| `hornet.pad`, `buffalo.pad`, `beetle.pad`, `seahorse.pad`, `catfish.pad`, `crawfish.pad`, `rhino.pad`, `tiger.pad` | 5000 | senha sem chefes vencidos, seleção de fases (pronta no 2400) e o começo da fase |
| `doppler1.pad` | 5000 | o mesmo com os oito chefes vencidos (seleção pronta no 2750): primeira fase do laboratório |

Gerados por `games/mmx3/scripts/stage_pads.py`; as senhas, por `games/mmx3/scripts/password_pad.py`.

Os quadros valem para a ROM base do rom.toml. Para conferir um trajeto novo, use `SNESRECOMP_SHOT_FRAMES` e veja os PNGs. Com save states perto do ponto que interessa, cada tentativa leva segundos.

Variáveis de ambiente do snesrecomp úteis para testes reproduzíveis:

- `SNESRECOMP_SHOT_FRAMES=600,900`: salva screenshots no diretório corrente nesses quadros.
- `SNESRECOMP_EXIT_FRAME=1500`: sai nesse quadro.
- `SNESRECOMP_PAD_SCRIPT="900:START"`: controle por script; quando está definido, a entrada ao vivo é ignorada.

## 5. Gerar o código recompilado

Todo o código gerado sai da ROM e fica em `games/mmx1/gen/`, que nunca vai para o git. Os trajetos de `games/mmx1/scripts/pads/` levam o jogo pelos mesmos caminhos, sempre com as mesmas entradas. O antigo `games/mmx1/scripts/pad_intro.sh` (variável `SNESRECOMP_PAD_SCRIPT`) tem a mesma entrada do `intro.pad`, mas perde os passos depois do 256.

Há dois ciclos. O primeiro (validação por rotina) foi o original. O segundo (comparação por quadro) é o atual: ele confere também as rotinas que caem no interpretador no meio e as que cedem a vez ao escalonador, que o validador por rotina não consegue conferir.

### Ciclo por quadro (atual)

```
# 1. Profile de cada trajeto (ROM pura) e um log só com todos
EXE=build/windows-msvc/Release/maverick-hub.exe; ROM="roms/Mega Man X (USA) (Rev 1).sfc"; P=games/mmx1/scripts/pads
$EXE --headless "$ROM" --pad $P/intro.pad --exit-frame 9000 --profile 8192 2> scratch/prof/intro.log
$EXE --headless "$ROM" --pad $P/menus.pad --exit-frame 4600 --profile 8192 2> scratch/prof/menus.log
$EXE --headless "$ROM" --pad $P/attract.pad --exit-frame 18500 --profile 8192 2> scratch/prof/attract.log
for s in 1 2 3 4 5 6 7 8; do $EXE --headless "$ROM" --pad $P/stage$s.pad --exit-frame 7540 --profile 8192 2> scratch/prof/stage$s.log; done
cat scratch/prof/intro.log scratch/prof/menus.log scratch/prof/attract.log scratch/prof/stage*.log > scratch/prof/all.log

# 2. Geração de tudo o que o autogen aceita, inclusive o que cede a vez
python -I tools/recompiler/build_gen.py "$ROM" scratch/prof/all.log games/mmx1/gen --prefix mmx1 --config games/mmx1/config/recomp.toml --fibers
cmake --preset windows-msvc && cmake --build --preset windows-release

# 3. Save states no começo dos trechos que interessam (ROM pura), para pular o boot
$EXE --headless "$ROM" --pad $P/menus.pad --save-state 1700:scratch/states/menus_1700.sav --exit-frame 1700
$EXE --headless "$ROM" --pad $P/attract.pad --save-state 8900:scratch/states/attract_8900.sav --exit-frame 8900
$EXE --headless "$ROM" --pad $P/stage1.pad --save-state 3114:scratch/states/stagesel_3114.sav --exit-frame 3114

# 4. Bisseção em grupo com o comparador por quadro, um trajeto por vez (paralela)
python -I tools/recompiler/bisect_compare.py $EXE "$ROM" games/mmx1/gen scratch/b_intro --fibers --pad $P/intro.pad --frames 9000
python -I tools/recompiler/bisect_compare.py $EXE "$ROM" games/mmx1/gen scratch/b_menus --fibers --pad $P/menus.pad --frames 4600 --load-state 1700:scratch/states/menus_1700.sav
python -I tools/recompiler/bisect_compare.py $EXE "$ROM" games/mmx1/gen scratch/b_attract --fibers --pad $P/attract.pad --frames 18500 --load-state 8900:scratch/states/attract_8900.sav
# (fases: --pad $P/stageN.pad --frames 7540 --load-state 3114:scratch/states/stagesel_3114.sav; o mesmo estado serve para as oito)

# 5. Uso: só as aprovadas em todos os trajetos (interseção das listas approved.txt)
build/windows-msvc/Release/maverick-hub.exe "roms/Mega Man X (USA) (Rev 1).sfc" --recomp on --fibers on --recomp-only scratch/bisect/approved.txt
```

Para o X2 é o mesmo ciclo com outros nomes. Os profiles saem dos trajetos de `games/mmx2/scripts/pads`, e a geração é:

```
python -I tools/recompiler/build_gen.py "roms/Mega Man X2 (USA).sfc" scratch/x2/prof_all.txt games/mmx2/gen --prefix mmx2 --config games/mmx2/config/recomp.toml --fibers
```

Os endereços do X2 ficam nos bancos $00-$3F, e a tabela `[recomp.wram]` do recomp.toml diz de onde ler o código que o jogo copia para a WRAM (docs/context/mmx2-motor.md). O X3 é igual, trocando `mmx2` por `mmx3` e a ROM (docs/context/mmx3-motor.md).

Opções úteis do bisect_compare.py:

- `--pad arquivo`: o trajeto (padrão: o do pad_intro.sh).
- `--load-state N:arquivo`: cada execução começa do save state do quadro N, o que pula o boot. `--frames` continua contando do boot.

O bisect_compare.py roda cada grupo de rotinas candidatas junto com a base e reprova o grupo se o comparador vir um quadro divergente ou se o jogo travar (lag demais). Os grupos reprovados são divididos até isolar a rotina. O resultado fica em `approved.txt` e `rejected.txt`. No fim, ele roda a base com todas as aprovadas juntas. Se essa execução falhar, a falha vem de uma interação entre rotinas que passam sozinhas: o script minimiza o conjunto (delta debugging, ddmin) até um conjunto mínimo que ainda falha, reprova uma rotina dele e repete. Os conjuntos achados ficam em `interactions.txt`.

Vários profiles podem ser concatenados num só log para o build_gen. Uma rotina vista com M/X diferente em dois logs, ou diferente da lista acumulada em `gen/routines.txt`, vira MULTI-MX e fica registrada em `gen/multi_mx.txt`, de onde não sai mais.

Sem `--pad`, o bisect_compare.py usa a entrada do `intro.pad` (boot, título e fase de introdução jogada com direita, tiro e pulo). Use `--frames 9000`: o X morre perto do quadro 5800, e esse trecho já expôs dois problemas ($80EFBE e o estouro do interpretador).

Cada execução tem limite de tempo (`--timeout`, padrão 600 s). Uma execução que estoura conta como reprovada. Sem esse limite, um grupo que leva a CPU à armadilha $808097 prende a bisseção para sempre, porque o interpretador aborta cada chamada só depois de 20 milhões de instruções e o executável nunca chega ao quadro de saída. Com 14 execuções em paralelo, uma bisseção completa de 4.500 quadros leva cerca de 25 minutos.

O build_gen troca as chamadas do C gerado (`func_table_call_jsr`/`func_table_call`) por `snes_call_jsr`/`snes_call_jsl` (backends/snes/snes_call). Quando o alvo não tem versão nativa, esse fallback interpreta com a pilha como está, sem o retorno sentinela do snesrecomp, e adia as interrupções para o laço temporizado (ver propostas 8 e 9 em docs/upstream/snesrecomp-propostas.md). Um gen de outra versão da tabela é recusado pelo executável (hoje a 5, em que os símbolos levam o prefixo do jogo, para o X1 e o X2 caberem no mesmo programa).

O build_gen passa `--call-width propagate` ao autogen_ext.py (padrão). Depois de JSR/JSL, o código gerado continua com o M/X em que a rotina chamada volta, e não com o de antes da chamada, como faz o autogen original. Rotinas em que isso dá duas larguras no mesmo endereço não são geradas. `--call-width off` volta ao comportamento original, e `refuse` recusa todo chamador de rotina que volta com outra largura. Detalhes na proposta 7 de docs/upstream/snesrecomp-propostas.md.

### Ciclo por rotina (original)

O ciclo tem quatro passos: profile, geração, validação e filtro.

```
# 1. Profile: quais rotinas rodam (pode repetir com outros trajetos; as listas se acumulam)
. games/mmx1/scripts/pad_intro.sh
SNESRECOMP_EXIT_FRAME=9001 build/windows-msvc/Release/maverick-hub.exe --headless "roms/Mega Man X (USA) (Rev 1).sfc" --profile 8192 2> scratch/profile.log

# 2. Geração: autogen do snesrecomp, excluindo o que chega ao escalonador ([recomp.tasks] do recomp.toml)
python -I tools/recompiler/build_gen.py "roms/Mega Man X (USA) (Rev 1).sfc" scratch/profile.log games/mmx1/gen --prefix mmx1 --config games/mmx1/config/recomp.toml
cmake --preset windows-msvc && cmake --build --preset windows-release

# 3. Validação lockstep de todas as chamadas (lento: cerca de 7 min até o quadro 5000)
SNESRECOMP_VALIDATE_MAX=1000000 SNESRECOMP_EXIT_FRAME=5001 build/windows-msvc/Release/maverick-hub.exe --headless "roms/Mega Man X (USA) (Rev 1).sfc" --recomp validate 2> scratch/validate.log

# 4. Filtro: só ficam as rotinas aprovadas (sem falha e sem chamada pulada)
python -I tools/recompiler/build_gen.py "roms/Mega Man X (USA) (Rev 1).sfc" scratch/vazio.log games/mmx1/gen --prefix mmx1 --config games/mmx1/config/recomp.toml --validated scratch/validate.log
cmake --build --preset windows-release
```

Repita os passos 3 e 4 até o número de rotinas parar de mudar. `scratch/vazio.log` é um arquivo vazio: sem profile novo, a lista acumulada é usada como está. O motivo de cada rotina excluída fica em `games/mmx1/gen/excluded.txt`.

Observações:

- O validador aceita no máximo 256 rotinas por execução. Acima disso, use `--recomp-range a:b` em execuções separadas.
- Se o modo `on` travar, faça bisseção com `--recomp-range` para achar a rotina. Se o stderr mostrar `recomp_interp: $XXXXXX exceeded ... pc=80:8097`, a execução saiu dos trilhos e caiu num BRK ou COP: $808097 é a armadilha desses vetores, não o escalonador (ver docs/context/mmx1-escalonador.md). Exclua a rotina no `recomp.toml` (em `yield`, se os chamadores também precisarem sair, ou em `[recomp.exclude]`) e investigue a causa.

## 6. PlayStation (X4 a X6)

O recompilador lê o executável de dentro do disco e traduz todas as rotinas de uma vez: não há profile nem bisseção. O console e o motor estão em `docs/context/mmx4-motor.md`; o que é só do X5, em `docs/context/mmx5-motor.md`, e só do X6, em `docs/context/mmx6-motor.md`.

```
python tools/recompiler/psx_recomp.py games/mmx4/config/recomp.toml --disc "roms/Mega Man X4 (USA).cue" --out games/mmx4/gen
python tools/recompiler/psx_recomp.py games/mmx5/config/recomp.toml --disc "roms/Mega Man X5 (USA).cue" --mod tweaks="Mega Man X5 Tweaks.xdelta" --out games/mmx5/gen
python tools/recompiler/psx_recomp.py games/mmx6/config/recomp.toml --disc "roms/Mega Man X6 (USA) (v1.1).cue" --out games/mmx6/gen
cmake --preset windows-msvc && cmake --build --preset windows-release
```

Sem a pasta `gen` de um jogo, ele roda no interpretador.

O X5 traz código em overlays e tem o mod Tweaks; o recomp.toml dele diz onde está cada um. `--mod nome=arquivo` acrescenta uma versão modificada do disco, a partir do `.xdelta` ou de uma imagem já pronta. As rotinas iguais nos dois saem uma vez só. Sem `--mod` o jogo original fica todo nativo, e com o mod só o que ele não mudou.

**Versão nova do Tweaks**: troque o `.xdelta` no comando. O recompilador avisa que o executável do mod é de outra versão, com o SHA-256 dele, e segue. Se deu certo, ponha esse SHA-256 em `exe_sha256`, em `games/mmx5/config/recomp.toml`; se a tabela de overlays do mod mudou de lugar, os endereços ficam no mesmo arquivo. Depois rode a comparação de todas as fases com `--patch`.

### psx-run

`build\windows-msvc\Release\psx-run.exe` roda um disco (ou um programa .exe de PlayStation) sem janela e sem som, para desenvolver e testar. Os quadros são contados do boot. As opções estão no começo de `tools/psx-run/main.c`; as mais usadas:

```
psx-run "roms/Mega Man X4 (USA).cue" --native 1 --pad games/mmx4/scripts/pads/intro_x.pad --frames 5300 --shot 5300:scratch/x4 --save 5300:scratch/x4_5300.sav
psx-run "roms/Mega Man X4 (USA).cue" --native 1 --load scratch/x4_5300.sav --frames 5900 --monkey 5300:1 --compare 1
```

Com `--load`, a contagem continua do quadro do estado: o segundo exemplo roda 600 quadros. A linha "1 rotinas mudadas ficam no interpretador", ao carregar um estado, é esperada: a biblioteca da Sony troca o trecho 800EDB2C com o kernel ao ligar o controle, e ele nunca é chamado dali.

`--compare 1` roda cada quadro no interpretador e no código gerado e para na primeira diferença de estado (sai com 3).

Outras que ajudam a estudar um jogo ou um mod:

- `--patch arquivo` aplica um PPF ou xdelta; com `--patch-cache arquivo`, o disco feito do xdelta é guardado e a próxima rodada abre na hora.
- `--disc-hash 1` escreve o SHA-256 do disco como o jogo o lê, para conferir o patch contra outra ferramenta.
- `--watch endereço` escreve os bytes a cada mudança, e `--trace endereço`, cada chamada de uma rotina.
- `--audit 1` confere a cada quadro que as rotinas geradas em uso são as que estão na RAM: serve aos jogos com overlays.
- `--objects prefixo` recorta cada tipo de objeto que aparece, para o catálogo do brilho.

### Comparação de todas as fases

```
python games/mmx4/scripts/compare.py --who x
python games/mmx4/scripts/compare.py --who zero
python games/mmx5/scripts/compare.py --who x
python games/mmx5/scripts/compare.py --who x --patch "Mega Man X5 Tweaks.xdelta" --cache scratch/tweaks.disc
python games/mmx6/scripts/compare.py --who x
python games/mmx6/scripts/compare.py --who x --view --extra "--fix all"
```

Cada caso começa num trecho de uma fase e aperta botões sozinho por 1.500 quadros, com a comparação ligada: 24 casos por personagem no X4, uns 45 segundos cada rodada com 8 em paralelo, 19 no X5 e 23 no X6. O que é comum a eles está em `tools/psx-run/stages.py`. `--fix nomes` liga as correções do X6 no `psx-run`. Sai com 1 se algum divergir. `--checkpoints all` passa por todos os pontos de retorno; `--view --shots pasta` só grava as telas; `--extra "--wide 53 --mid 1"` liga melhorias; `--jobs` e `--frames` mudam a carga. Um caso que estoura o tempo numa máquina ocupada conta como falha: repita só ele, com `--only` e menos `--jobs`.

A comparação prova que o código gerado faz o mesmo que o interpretador daqui. Quem confere o console em si são os testes de hardware abaixo.

### Testes de hardware (ps1-tests)

Os programas do [ps1-tests](https://github.com/JaCzekanski/ps1-tests) (MIT) trazem o resultado de um console de verdade. Eles não vêm no repositório: baixe o `tests.zip` do release build-158 e a fonte dele, e extraia cada um numa pasta de `scratch/`.

```
python -I tests/psx/ps1_tests.py --bin scratch/ps1tests/bin --ref scratch/ps1tests/src/ps1-tests-master --out scratch/ps1tests/out
```

O script escreve quantas linhas ou pixels diferem em cada teste. Não há aprovado e reprovado, porque vários medem o tempo exato do barramento, que este console não imita. A tabela do que se espera está em `docs/context/mmx4-motor.md`; rode de novo depois de mexer em `backends/psx`.
