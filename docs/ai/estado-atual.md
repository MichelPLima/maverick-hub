# Estado atual

Fase: trabalho da V1 (definição em docs/context/projeto.md, plano em docs/context/v1-plano.md). No desktop já existem as melhorias da V1: hub, filtros, MSU-1, widescreen e 120 fps, todas atrás de opção desligada. A HUD nova saiu em 15/12/2026, a pedido do usuário. O Android compila e roda no emulador (docs/android.md). Falta testar num aparelho arm64, a cobertura das fases dos chefes e o acabamento (lista em "Próximo passo").

O trabalho da V1 até o segundo retorno do Odin está commitado (e3c8afd e os do README) e no GitHub (github.com/MichelPLima/maverick-hub, privado, branch fase1-rom-verify). O terceiro retorno (inimigos no widescreen, tarja da abelha, dificuldade e mods) está no commit faec841, também no GitHub. O pré-lançamento está no 4ac186b (licença, Voltar ao hub, idiomas, mapa do MSU-1) e no 233aeed (instalar mod de uma pasta), também no GitHub.

## Feito

- ROM base do X1: Mega Man X (USA) (Rev 1), arquivo .sfc sem header, 1.572.864 bytes, SHA-256 B8F70A6E7FB93819F79693578887E2C11E196BDF1AC6DDC7CB924B1AD0BE2D32. A cópia local fica em roms/ (fora do git) e o hash está em games/mmx1/config/rom.toml.
- Repositório git iniciado. O trabalho está na branch fase1-rom-verify (a main tem só o commit inicial). Todo o trabalho de 14/12/2026 está commitado: a primeira parte em c1408b6 e a da tarde no commit seguinte.
- Build de desktop com CMake e o compilador da Microsoft (Ferramentas de Build do VS 2022). O passo a passo completo, inclusive os ciclos de geração, está em docs/build.md. O SDL2 2.32.10 fica em deps/, fora do git.
- core/util/sha256 (implementação própria) e core/launcher/rom_verify, com CLI em tools/rom-verify.
- third_party/snesrecomp é submódulo (MIT, com LakeSnes). Compila sem alterações.
- Executável mmx1 (games/mmx1/src/main.c): confere a ROM e roda no modo "timed" do snesrecomp.
  - Opções: --profile N, --recomp off|validate|on, --recomp-range a:b, --recomp-only arquivo, --fibers off|on, --compare N, --pad arquivo, --exit-frame N, --save-state N:arquivo e --load-state N:arquivo.
  - Uma lista vazia em --recomp-only quer dizer "nenhuma rotina".
- Feito em 14/12/2026:
  - **core/fiber**: troca de contexto, com backend win32 (CreateFiberEx) testado e ucontext escrito, mas não compilado. O teste fica em tests/core/test_fiber.c.
  - **backends/snes/task_fibers**: as rotinas geradas que cedem a vez rodam em fibers, e o yield original roda na CPU emulada. O desenho está em docs/context/mmx1-escalonador.md, seção "Fibers". Fica atrás de `--fibers on`, que vem desligado.
  - **backends/snes/frame_compare**: comparador por quadro no mesmo processo. Ele salva o estado, roda o quadro na ROM pura, restaura, roda o quadro recompilado e compara WRAM, VRAM, CGRAM e OAM. As máscaras do X1 ficam no main.c (pilha morta, descompressor do slot 6 e as temporizações de $0BA0 e do slot 6). Fica atrás de `--compare N`.
  - **tools/recompiler/bisect_compare.py**: bisseção em grupos com o comparador, em paralelo e com timeout por execução.
  - **tools/recompiler/autogen_ext.py**: `--extern`, para que um JMP para um ponto de troca vire chamada de cauda, e `--call-width propagate`, para que o M/X depois de JSR/JSL seja o que a rotina chamada devolve.
  - **build_gen.py --fibers**: gera também as rotinas que cedem a vez, marcadas como needs_fiber.
  - **Correções**:
    - pad_intro.sh: os START extras pausavam o jogo.
    - Banco do retorno de rotina interceptada.
    - Interceptação só com o M/X de entrada certo.
    - M/X depois de chamadas no gerador.
  - **docs/upstream/snesrecomp-propostas.md**: 7 propostas ao snesrecomp, com rascunho em inglês. Nenhum PR aberto.
  - **Licença do dizProjects**: não tem (registrado em docs/context/projeto.md). Serve só como referência de leitura.

- Feito na tarde de 14/12/2026 (ampliação da cobertura):
  - **backends/snes/pad_script**: script de controle lido de arquivo, sem o limite de 256 passos do snesrecomp (`--pad`). Os scripts antigos valem como estão: o mesmo estado no quadro 3000 com os dois.
  - **Save states** no mmx1: `--save-state N:arquivo`, `--load-state N:arquivo` (a contagem de quadros continua do N) e `--exit-frame N`. Conferido: o estado no quadro 6000 é idêntico com e sem o load no 3000.
  - **Trajetos** em games/mmx1/scripts/pads: `intro.pad` (o mesmo do pad_intro.sh, completo), `menus.pad` (OPTION MODE e PASS WORD) e `attract.pad` (sem entrada: as duas demos do modo de atração, uma fase interna e a mina do Armored Armadillo com a tela de armas).
  - **bisect_compare.py**: `--pad`, `--load-state` e minimização (ddmin) quando as aprovadas falham juntas (interactions.txt).
  - **build_gen.py**: rotina com M/X diferente entre profiles, ou contra a lista acumulada, vira MULTI-MX e fica em gen/multi_mx.txt. Antes valia a última largura, sem aviso.
  - **backends/snes/snes_call**: fallback próprio para o interpretador. O do snesrecomp empilhava um retorno sentinela além do retorno que o código gerado já empilhou; uma rotina interpretada que cedia a vez deixava a pilha da tarefa 2 bytes diferente da ROM. Era a causa da $80EFBE e da $80EE85. O fallback novo também adia NMI e IRQ para o laço temporizado e anda o contador da leitura automática do controle ao ler $4212. Acabaram os abortos do interpretador ($80:87B0, com o NMI preso em $80:819B) e as IRQs perdidas ($0BA0). O build_gen troca as chamadas no C gerado; versão da tabela 4.
  - **$80EFBE** saiu das exclusões.
  - **Comparador**: o frame_mask recebe a WRAM do início do quadro. Máscara do descompressor pela frente de escrita no banco $7F (a faixa fixa $7F0000–$7F7FFF dava falso positivo além de $7F8000); temporização do fim do laço do escalonador ($0B9D e $A0), do NMI na virada do quadro ($0B9E ±1) e do fim do descompressor ($F4). Detalhes em docs/context/mmx1-escalonador.md.
  - **docs/upstream/snesrecomp-propostas.md**: propostas 8 (NMI dentro do interpretador e $4212) e 9 (retorno sentinela). Nenhuma aberta.

- Feito em 15/12/2026 (V1, ainda sem commit):
  - **Apresentação própria**: o snesrecomp roda sempre headless; janela SDL2 + OpenGL 3.3 core (GLES 3.0 no Android) em core/host, com carregador de GL próprio (core/video/gl). backends/snes/snes_frame roda o quadro, extrai a imagem RGBA e as amostras do DSP sem reamostrar.
  - **Filtros** (core/video): original, nítido (sharp bilinear), scanlines e CRT (curvatura, máscara, vinheta); proporção pixel quadrado, TV 4:3 ou esticada; escala inteira. Shaders próprios.
  - **Áudio** (core/audio): dispositivo próprio a 48 kHz, reamostragem Hermite das amostras do DSP (32.040 Hz), controle de taxa de ±0,5% e mixer para o MSU-1. MMX_AUDIO_CAPTURE grava WAV no modo headless.
  - **Opções** (core/options): arquivo chave=valor (maverick-hub.cfg na pasta de dados do usuário), `--options` e `--set chave=valor`.
  - **Entrada** (core/input): teclado e controle, teclas de atalho (Esc/F1 menu, F2 filtro, F3 proporção, F11 tela cheia, F12 captura).
  - **Menu e hub** (core/ui): fonte bitmap própria com acentos, menu de opções que pausa o jogo, hub com X1 a X6 (só o X1 jogável), escolha da ROM por arrastar e soltar, conferida pelo rom.toml.
  - **MSU-1** (games/mmx1/src/mmx1_msu.c, core/audio/msu_pcm): estudo do driver de som em docs/context/mmx1-som.md. As faixas PCM do usuário substituem a música do SPC mantendo os efeitos; fade e parada seguem os comandos do jogo.
  - **HUD nova**: feita e retirada no mesmo dia, a pedido do usuário (sem o rosto do X ficou genérica). Os endereços e a técnica de mexer no OAM da PPU entre o NMI e a primeira linha estão em docs/context/mmx1-hud.md.
  - **Widescreen**: fork do ppu.c do LakeSnes em backends/snes/lakesnes (MIT, desenha E pixels a mais de cada lado numa imagem à parte, com a de 256 intacta) e ganchos do X1 em games/mmx1/src/mmx1_wide.c (tilemap, surgimento de inimigos, "objeto na tela?" e corte de sprites). Detalhes em docs/context/mmx1-widescreen.md.
  - **120 fps**: o fork do PPU grava os registradores de cada linha e o OAM de cada quadro, e redesenha numa cópia da PPU o quadro intermediário com rolagem e sprites interpolados. Só entra em telas de 100 Hz ou mais, ou com vsync desligado.
  - **Senhas**: games/mmx1/scripts/password_pad.py gera o trajeto que digita uma senha. 8441 2176 4423 leva à seleção de fases com os 8 chefes vencidos; 3475 5668 2581, sem nenhum.
  - **Ganchos de PC** (backends/snes/snes_hooks): encadeados no gancho do modo timed. A rotina que contém um gancho fica em `[recomp.exclude]`; hoje são $8087B0 (MSU-1), $80B5D0, $80B5DE, $80B620, $80B660, $80B668, $80D76A e $80DC36 (widescreen).
  - **Android** (platform/android, docs/android.md): projeto Gradle (AGP 8.5.2, NDK r28, SDK 36, minSdk 26) que compila o CMakeLists.txt da raiz com o SDL2 da fonte. HubActivity (pacote `org.maverickhub.app`) abre o seletor de arquivos do sistema (`host_request_file` por JNI) e entrega o arquivo como SDL_DROPFILE; a cópia só ganha nome definitivo depois de conferida (`host_adopt_file`). Tela deitada e cheia, GLES 3.0, stdout/stderr no logcat (`host_log_to_system`), pasta de dados na pasta externa do app, opções gravadas a cada mudança, menu aberto ao ir para o fundo (INPUT_ACTION_PAUSE). Backend de fiber em asm próprio para AArch64 e x86_64. Nesta máquina foram instalados o emulador do SDK e a imagem `system-images;android-34;google_apis;x86_64`, com o AVD `mmxhub_test` (WHPX funciona).
  - **Controles de toque** (core/input/touch): direcional, A B X Y, L R, Select, Start e MENU desenhados pelo core; toque rápido não se perde (fica apertado até o quadro ler). Na tela inicial, toque num jogo escolhe e o segundo toque joga; no menu, toque num item escolhe e o segundo muda o valor. Opção `input.touch` (auto, on, off), também no menu.
  - **Nome**: o projeto passou a se chamar **Maverick Hub** (sem o nome da Capcom). Pacote Android `org.maverickhub.app` (atividade HubActivity), pasta de dados `maverick-hub`, opções em `maverick-hub.cfg` (no desktop, o `mmx-hub.cfg` antigo é copiado na primeira vez), log `maverick-hub`. Identificadores internos e a pasta do repositório continuam `mmx`.
  - **Identidade visual** (core/ui/theme, core/video/font_heavy): fonte pesada própria (maiúsculas e algarismos de 8 linhas, traço duplo, largura proporcional) para títulos e selos; texto com degradê em faixas ("cromado"), contorno e sombra (`video_draw_text_styled`); painéis de metal com rebites, visor verde, cantos piscando, fundo com grade, riscos de velocidade e linhas de varredura. Tudo desenhado com retângulos e as fontes do projeto, nenhuma arte do jogo.
  - **Hub novo**: tela pensada em 480x270 unidades escalada para a tela toda (no Odin, 4 px por unidade). Título MAVERICK HUB, grade 3x2 com os selos X1 a X6 e a situação de cada jogo (JOGAR, SEM ROM, EM BREVE), visor com os dados do escolhido e as mensagens, rodapé de dicas que segue o último aparelho usado (teclado, controle ou toque: `hub_input_pad_used`). Setas andam na grade; tocar no visor confirma.
  - **Menu novo**: mesmo tema; a escala não diminui mais por altura, a lista rola em volta do cursor, com setas de rolagem.
  - **Ícone do app**: tools/art/app_icon.py desenha "MH" com a fonte pesada e grava os mipmaps do Android.
  - **Retorno do teste no Odin (15/12/2026)**: jogo redondo no original; 120 fps tremia, widescreen "não fazia nada", HUD nova genérica, menu sem botão Voltar. Feito:
    - 120 fps: os sprites do quadro do meio eram casados pela entrada do OAM, e o jogo muda a ordem das entradas a cada quadro (peças do X trocadas no quadro do meio). Agora o par é o mesmo desenho (tile, paleta, prioridade, espelho, tamanho) mais perto em qualquer entrada; sem par, o sprite anda como o vizinho com par mais perto, ou fica parado.
    - Ritmo por vsync em telas múltiplas de 60 Hz (`host_vsync_multiple`) e ordem das trocas no 120 fps: ver docs/android.md. Controle de taxa do som até 2%.
    - Painel de desempenho (`video.perf_hud`, core/ui/perf_hud), no menu como "Mostrar desempenho".
    - `video_image_create`/`video_draw_image` no core/video (imagens NEAREST); o shader das camadas agora multiplica a textura inteira.
    - Botão Voltar do Odin abre o menu (HubActivity.dispatchKeyEvent).
    - Widescreen com "Esticar" passou a valer; `--option-at` para testar opções no meio do jogo.
  - **Segundo retorno (15/12/2026)**:
    - HUD alternativa retirada (código, opção `mmx1.hud`, retrato e tools/art/hud_face.py).
    - HUD original nas bordas com widescreen (`mmx1.widescreen.hud`, padrão `edge`): as barras vão para x - extra (vida, arma) e x + extra (chefe) no OAM da PPU e voltam no fim do quadro. A tarja agora é pintada na imagem (`snes_frame_mask_wide`, também nas de 120 fps) e não cobre os pixels dessas barras (`ppu_wide_set_keep` no fork do PPU). Estado do jogo igual com `edge` e `center` (docs/context/mmx1-hud.md).
    - Engrenagem de opções em cada jogo disponível do hub (Tab, Y no controle ou toque nela, `INPUT_ACTION_OPTIONS`): abre o menu de opções antes de jogar, com "Voltar" no lugar de "Continuar" e "Sair do jogo". Música MSU-1 e 120 fps mudados ali valem quando o jogo começa.
    - Widescreen quebrava a fase de introdução (relato do Odin: sem inimigos, abelha invisível, tela voltando a 4:3): os ganchos que deslocavam o surgimento de inimigos foram retirados (docs/context/mmx1-widescreen.md, "Surgimento de inimigos"). Fora do jogo ($00D1/$00D2) as margens ficam pretas (a tela de computador do começo aparecia duplicada); com a câmera presa num ponto só (abelha, salas de chefe) não há tarja.
    - MSU-1: as faixas não vêm no app (direitos); o usuário põe `mmx1-<n>.pcm` em `<dados>/msu1/mmx1/` (no Android, `/sdcard/Android/data/org.maverickhub.app/files/msu1/mmx1/`), com n = número da música do jogo menos $10 (ver "Mapa do MSU-1" abaixo).
  - **Terceiro retorno (15/12/2026)**:
    - Widescreen, inimigos sumindo e aparecendo: os ganchos de surgimento voltaram (colunas S pixels para fora, S = margem arredondada para 32) junto com ganchos nas seis checagens de "objeto na tela?" ($80DDB4, $82806E, $82808F, $8280B4, $838948, $83963A). Medido com `MMX_OBJ_TRACE`: nenhum nascimento nem fim na margem visível até a abelha; nas oito fases sobram três nascimentos na margem, de objetos criados por outros objetos (docs/context/mmx1-widescreen.md).
    - Widescreen, tela 4:3 com tarjas depois da abelha: a trava da câmera não é min = max, e sim uma janela de 4 a 30 px; a regra agora é max - min <= 64. O modo de demonstração ($00D1 = 128) conta como jogo.
    - **Dificuldade** (games/mmx1/src/mmx1_diff.c, `mmx1.difficulty`, menu Jogo): Muito fácil (X 1/3, inimigos 3x), Fácil (1/2, 2x), Normal, Difícil (2x, 1/2), Pesadelo Maverick (morre no primeiro dano, inimigos 1/2). Ganchos no dano do X ($849D50, $849F59) e dos inimigos ($849E73). Conferido no intro.pad; chefes não testados (docs/context/mmx1-dificuldade.md).
    - **Mods** (core/mods, docs/context/mods.md): pasta `<dados>/mods/mmx1`, cada item um mod. Música = pasta de faixas MSU-1 (prefixo descoberto, também numa subpasta); tradução = .ips ou .bps, aplicado na ROM conferida ao abrir o jogo (BPS confere o CRC da origem; com patch a recompilação desliga). Menu Mods: Músicas, Tradução, Instalar mod (Android: seletor; .zip extraído pela HubActivity) e Abrir pasta de mods (desktop). A opção "Música MSU-1" saiu do menu; `mmx1.msu1` e a pasta msu1/mmx1 continuam valendo. core/util/fs (arquivos com UTF-8 no Windows), `host_open_folder`, `help` e `notice` no menu. Teste test_mods no ctest.
    - Depuração: `MMX_RAM_HOLD`, `MMX_OBJ_TRACE`, `MMX_HUB_OPTIONS_TEST=N`, `MMX_HUB_NOTICE`.
    - Menu: a lista só rola quando o cursor sai da vista (antes centralizava a cada mudança, e no toque o item saía de baixo do dedo e o segundo toque caía em outro). Visto no Odin.
  - **Pré-lançamento (15/12/2026)**: licença MIT (LICENSE, seção no README).
    - **Voltar ao hub** no menu do jogo (só quando o jogo veio do hub, com a recompilação desligada, que é o padrão). O snesrecomp não é desligado (o `snesrecomp_shutdown` chama `SDL_Quit` e fecharia a janela do hub): o jogo recomeça ao carregar a ROM de novo (`snes_loadRom` reseta o console). Os ganchos podem ser registrados de novo sem duplicar (`snes_hooks_add` ignora o repetido) e o widescreen esquece as faixas (`mmx1_wide_reset`). Conferido com `MMX_HUB_AUTOPLAY=2 MMX_TO_HUB_AT=400`: duas idas e voltas, a segunda começa do logo da Capcom.
    - **Idiomas** (core/ui/i18n): `tr()` pelo texto em português, tabela com inglês e espanhol (93 textos, formatos conferidos; inclui o painel de desempenho). Menu e hub traduzem ao desenhar; nomes de mods e títulos dos jogos ficam como estão. `ui.language` (auto pelo `SDL_GetPreferredLocales`, que no Android lê o idioma do sistema; fora dos três, inglês), em Geral > Idioma. Fontes com Ñ/ñ e Ü; ¿ e ¡ não existem, e os textos não usam. Os avisos do Android (HubActivity) seguem o idioma do sistema.
  - **Mapa do MSU-1** (conferido com um pacote real do X1 em roms/mods/music/mmx, 33 faixas): faixa = música − $10, de $11 a $30. Antes era a música em decimal, o que não batia com nenhum pacote. A $10 (abertura) fica no SPC. A conferência foi feita comparando o som do SPC com as faixas, por cromagrama, em 14 músicas (intro, título, senha, seleção, apresentação do chefe e as oito fases); detalhes em docs/context/mmx1-som.md. Com o pacote como mod, o stage1.pad toca as faixas certas. ctest 5/5.
  - **Instalar mod de uma pasta** (Android, 233aeed): item no menu Mods que abre o seletor de pastas e copia os .pcm, .msu, .ips e .bps para a pasta de mods (docs/context/mods.md). Conferido no emulador; falta ver no Odin com o pacote de 218 MB.
  - **Trajetos das fases** (games/mmx1/scripts/stage_pads.py): os oito `stageN.pad`, do boot, com a senha sem chefes, o cursor da seleção até a fase ($1E65 = número da fase; B ou Y escolhem, A e START não) e blocos de corrida com pulo, tiro e dash.
  - **Widescreen, tarja**: a margem além dos limites da câmera da sala ($1E56/$1E58) fica preta (`mmx1.widescreen.bars`, ligada por padrão com o widescreen). Detalhes em docs/context/mmx1-widescreen.md.
  - **Depuração** no mmx1: `--perf` (tempo médio por quadro), `--shot`, `--window-shot`, `--interp-shot`, MMX_SOUND_TRACE, MMX_VOICE_TRACE, MMX_SOUND_INJECT, MMX_RAM_DUMP, MMX_RAM_POKE, MMX_PPU_INFO, MMX_HUB_TEST e MMX_MENU_TEST (ver docs/build.md).

## Resultado atual

- 15/12/2026, terceiro retorno: o gen foi refeito com as rotinas dos ganchos novos fora (415 rotinas). Com `--recomp on --fibers on --compare 5`: intro 0 divergências (9000 quadros, depois dos mods também), menus 0 (do estado 1700), fases 1, 3 e 6 0. ctest 5/5.

- 15/12/2026, cobertura das fases dos chefes: trajetos `stage1.pad` a `stage8.pad` (senha, seleção de fases e o começo de cada fase), profiles somados aos três de antes: 493 rotinas na lista (41 MULTI-MX fora), o autogen gera 417 (25 cedem a vez; antes 345). Com as 417 e `--recomp on --fibers on --compare 5`, sem bisseção (nenhuma reprovou):
  - intro 0 divergências (16 de lag), menus 0 (4), atração 0 (367);
  - fases 1 a 8, do estado da seleção (3114) ao 7540: 0 divergências em todas (lag 152, 38, 18, 62, 24, 39, 6 e 20);
  - nenhum aborto do interpretador, nenhuma fiber descartada. O gen anterior (345) ficou em scratch/v1/gen_backup_345.

- Antes (15/12/2026), depois das exclusões do widescreen: o gen tinha 345 rotinas (351 menos as que contêm ganchos). Com `--recomp on --fibers on --compare 5`, widescreen e HUD desligados:
  - intro, do boot ao 9000: 0 divergências, 16 de lag;
  - menus, do 1700 ao 4600: 0 divergências, 4 de lag;
  - atração, do 8900 ao 18500: 0 divergências, 367 de lag;
  - nenhum aborto do interpretador.
- Com a HUD ligada, a intro também dá 0 divergências (inclusive no OAM).
- Depois do trabalho do Android (toque, host, menu), os três trajetos deram de novo 0 divergências, com lag de 16, 4 e 367 e nenhum aborto.
- Android, emulador x86_64 (Android 14, WHPX, GL por software): com `--recomp on --fibers on`, as 345 rotinas em uso e o backend asm-x86_64, sem erro até a fase de introdução. Release: emulação em cerca de 7,6 ms por quadro (desktop MSVC na mesma máquina: cerca de 9,5 ms). O quadro inteiro no emulador fica em cerca de 18 ms por causa do GL por software.

Resultado anterior (14/12/2026):

- Profiles dos três trajetos: 437 rotinas distintas. A lista acumulada tem 406 (31 MULTI-MX fora, 8 delas antes geradas). O autogen gera 351, das quais 24 cedem a vez; só os pontos de troca ficam excluídos.
- Bisseção com `--recomp on --fibers on` nos três trajetos: as 351 aprovadas em todos, nenhuma rejeitada. Execuções finais com as 351 e o mesmo executável:
  - intro, do boot ao quadro 9000: 0 divergências, 16 quadros de lag; 1.234 yields (5 do interpretador), todos retomados;
  - menus, do boot ao 4600: 0 divergências, 7 de lag;
  - atração, do save state 8900 ao 18500: 0 divergências, 370 de lag (a base sem rotinas também tem 370);
  - nenhum aborto do interpretador, nenhuma fiber descartada.

## Descobertas sobre o X1

- O escalonador cooperativo está em docs/context/mmx1-escalonador.md. Resumo:
  - sete slots de 16 bytes a partir de $30;
  - laço em $808099;
  - yield em $808100 (1 quadro) e em $80810C (A quadros);
  - criação em $80813B e saída em $8080F8;
  - o slot 6 é a tarefa de segundo plano (descompressor) e só cede a vez depois do NMI ($808121).
- $808097 é a armadilha de COP, BRK e ABORT. O `pc=80:8097` no estouro do interpretador quer dizer que a execução saiu dos trilhos.
- $0B9B conta quadros lógicos e $0B9E conta NMIs.
- Algumas rotinas voltam com outro M/X: $82:833E faz `REP #$30` e só `SEP #$20` antes do RTL, devolvendo X em 16 bits. Os chamadores contam com isso. Era a causa de $819435 (menu do título) e de $8193B2 travarem.
- A temporização de IRQ ($0BA0) e o progresso do slot 6 variam com a velocidade do código nativo, sem mudar o resultado. O comparador conta esses casos à parte e não os trata como divergência.
- O validador lockstep por rotina do snesrecomp dá falsos positivos de NMI (o primeiro byte divergente é $0B9E ou $0BA0). O comparador por quadro substituiu esse validador no ciclo.

## Quebrado ou em aberto

- Nove rotinas deixaram de ser geradas com `--call-width propagate`, porque o autogen só admite uma largura por endereço: $8193B2, $819435, $8199D3, $81F6AB, $839B56, $83C316, $83FD7B, $8491BE e $87A07F. Antes elas eram geradas erradas sem aviso. Rodam no original.
- core/fiber: o backend ucontext (Linux e macOS) nunca foi compilado. O backend AArch64 do Android compila e a desmontagem foi conferida, mas nunca rodou (não há aparelho arm64 aqui; o x86_64 rodou no emulador).
- Com fibers, o SMK_RECOMP_MAXDEPTH (limite de profundidade da tabela de despacho) fica desligado.
- O gancho padrão do snesrecomp (modo on sem fibers) ainda tem o bug do banco no retorno e o limite de 128 interceptações. Com `--fibers on` o gancho é o nosso, sem esses problemas. As chamadas feitas pelo código gerado já passam pelo snes_call nos dois modos. Propostas 2 e 5.
- O pad_intro.sh (variável SNESRECOMP_PAD_SCRIPT) continua cortado em 256 passos pelo snesrecomp; use games/mmx1/scripts/pads/intro.pad com `--pad`.
- As 31 rotinas MULTI-MX não são geradas. Como o gancho com fibers só intercepta quando o M/X de entrada bate, daria para gerar cada uma para a largura mais comum.
- 53 rotinas da lista não são geradas pelo autogen (largura dupla, construções recusadas); ver a saída do build_gen.
- **Trava no fim da fase de introdução (relato do Odin, 15/12/2026)**: na cena do Vile, o jogo fica parado com Zero, X e Vile em pé, e nada acontece. Ainda não reproduzido. Não se sabe quais opções estavam ligadas no Odin (o aparelho não estava conectado para ler o maverick-hub.cfg). Suspeitos:
  - widescreen: ganchos de "objeto na tela?" e de surgimento (mmx1_wide.c);
  - dificuldade: dano do X (mmx1_diff.c), já que a luta com o Vile depende da vida do X;
  - MSU-1: o gancho pula o envio da música ao SPC e a cena pode esperar algo do som (mmx1_msu.c).
  Com Normal, widescreen desligado e sem MSU-1, os ganchos não mudam nada.
- **Trajeto da fase de introdução até o Vile** (em andamento, fora do git em scratch/vile/):
  - route.pad: do boot ao quadro 13920 (os trechos da busca depois disso não foram gravados nele);
  - route.py: busca gulosa de trechos de 240 quadros (corrida, pulo, dash, pulo na parede), escolhe por x − y/2; YMAX é o y máximo antes de contar como queda; sheet.py junta capturas;
  - save states sNNNN.sav no caminho; o mais adiantado é s18000.sav (x ≈ 7478, onde a busca parou; pode ser a chegada ao Vile, mas a música não trocou e a tela não foi vista).
  - Testes com vida infinita (`MMX_RAM_HOLD=0BCF:10`). Posição do X: $0BAD (x) e $0BB0 (y); vida em $0BCF.
  - O que se aprendeu: há três abelhas, cada uma trava a câmera até ser destruída. Funciona andar até ela aparecer, recuar 160 quadros, virar para a direita e atirar sem parar. Quando ela cai, a pista desaba e o X desce para um piso mais baixo (y ≈ 575); dali sobe com pulo na parede (direita segurada e B a cada 20 a 32 quadros). Morte por queda devolve o X ao checkpoint (x volta a valores baixos).
- Os trajetos das fases dos chefes cobrem só o começo de cada uma (cerca de 4.000 quadros correndo para a direita); nenhum chega ao chefe.
- Widescreen: três nascimentos de objetos (criados por outros objetos) ainda acontecem na margem. Sala de chefe não vista com widescreen. Com ele ligado o jogo muda (objetos ficam vivos na margem) e os trajetos gravados deixam de valer.
- 120 fps: não foi visto numa tela de 120 Hz (a tela de teste é de 59 Hz). Os sprites são casados pela entrada do OAM; um objeto que troca de entrada entre dois quadros acompanha só a rolagem.
- HUD nas bordas com widescreen: a barra do chefe não foi vista numa luta de verdade.
- Mods: testados com patches e faixas sintéticos; falta um pacote MSU-1 completo e uma tradução publicada. A instalação de um .zip pelo seletor foi conferida no Odin (extraiu, moveu e já escolheu o pacote). Zip só no Android.
- MSU-1: a numeração foi conferida com um pacote real em 14 das 33 músicas. Chefes, vinhetas (fase concluída, arma nova), fases da Sigma e final não foram vistos; seguem a mesma regra, mas sem conferência. A $10 (abertura) fica no SPC: nenhuma faixa bateu com clareza. Não foi ouvido no Odin.
- Android: no Odin 2 Portal o jogo roda (fibers AArch64, 120 fps medido pelo painel). Som e controle embutido funcionam pelo relato do usuário. Os 120 fps corrigidos ainda não foram vistos pelo usuário; o widescreen mostrou um defeito pequeno de tiles na margem da mina (quadro 4900 do stage3.pad). Os botões de toque cobrem um pouco da imagem do jogo (L, R, MENU, Select e Start são translúcidos). Sem "Voltar ao hub", "Sair do jogo" fecha o app.
- Desempenho: a emulação (LakeSnes) leva de 8 a 10 ms por quadro nesta máquina. Com 120 fps há mais um desenho da PPU por quadro; num celular mais fraco pode não sobrar tempo. Não medido em aparelho.
- 42 alvos de chamada não podem ser analisados pelo `--call-width` (pilha manipulada, salto indireto) e são supostos preservando o M/X.
- O --record precisa do ffmpeg no PATH, o que não foi verificado.

## Decisões tomadas

As cinco decisões técnicas de 14/12/2026 estão na seção "Decisões técnicas" de docs/context/projeto.md: execução híbrida, validação por quadro lógico, fibers para o escalonador, contribuições upstream e diferencial em relação ao mstan.

## Próximo passo

0. Trava na cena do Vile (ver "Quebrado ou em aberto"):
   - ver a tela no scratch/vile/s18000.sav e terminar o trajeto até a cena, tirando o `MMX_RAM_HOLD` antes da luta com o Vile;
   - salvar um estado logo antes da cena e rodá-la até o fim com tudo desligado e depois ligando uma melhoria por vez (widescreen, cada dificuldade, MSU-1 com o pacote real);
   - perguntar ao usuário as opções que estavam ligadas, ou ler o maverick-hub.cfg do Odin por adb;
   - gravar o trajeto completo em games/mmx1/scripts/pads/ (por exemplo intro_full.pad).

1. Rumo a um pré-release v0.9 beta público (decidido em 15/12/2026; a v1.0 fica para quando a recompilação estiver ligada por padrão e o jogo tiver sido zerado nela):
   - feito: licença MIT, "Voltar ao hub", hub em três idiomas;
   - feito: mapa das faixas MSU-1 (música − $10), conferido com o pacote do usuário;
   - usuário zerar o X1 no Odin (widescreen e outra dificuldade) e anotar o que quebrar;
   - depois: repositório público e release com o APK, README explicando a ROM própria e a recompilação experimental.
2. Cobertura mais funda: trajetos que cheguem aos chefes (save states no meio das fases e tentativas com capturas), a Sigma (estado em scratch/states/sigma1_4650.sav, senha com os oito vencidos). Serve também para testar a tarja do widescreen numa sala de chefe, a barra do chefe nas bordas e a tabela do MSU-1.
3. Acabamento da V1: "Voltar ao hub" no menu do jogo. (O rom.toml já vai embutido no executável.)

Próximos passos anteriores (fase 1), ainda válidos:

1. Mais cobertura de jogo de verdade:
   - roteirizar a fase de introdução até o fim, para chegar à seleção de fases, com save states a cada trecho e screenshots (cada tentativa leva segundos);
   - ou descobrir uma senha válida (a rotina de conferência roda no END da tela de senha; o menus.pad já passa por ela) para pular direto para fases com chefes vencidos;
   - depois, profiles das fases dos chefes, nova geração e bisseção.
2. Gerar as MULTI-MX para a largura mais comum, contando com a checagem de M/X de entrada do gancho.
3. Gerar as nove rotinas de largura dupla (ensinar o autogen_ext a duplicar o trecho a partir do ponto em que as larguras se encontram).
4. Propostas ao snesrecomp: abrir issues ou PRs só com confirmação do usuário. As mais importantes agora são a 9 (retorno sentinela), a 5 (banco no retorno) e a 7 (M/X depois de chamadas).

## Pendências de decisão

- Nenhuma no momento. (O nome foi decidido em 15/12/2026: Maverick Hub.)
