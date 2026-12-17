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

- **Trava na cena do Vile (16/12/2026, corrigida)**: o maverick-hub.cfg do Odin (lido por adb) tinha Muito fácil, widescreen e 120 fps; o MSU-1 estava desligado de fato (`mmx1.mods.music = off`, sem faixas). Causa: a escala de dano da dificuldade. O Vile na armadura (objeto id 50) tem 127 de vida e a luta é de roteiro; com os inimigos 3x e o X atirando, a vida dele zera, a armadura é tratada como destruída e a cena para (X paralisado, Vile de pé). Achado também: no Difícil e no Pesadelo o X morre na luta (no original a vida para em 1) e a fase de introdução não termina. Correção em mmx1_diff.c: enquanto houver objeto id 50 vivo, o dano fica o original nos dois sentidos (docs/context/mmx1-dificuldade.md). Conferido no desktop do estado 19900 nos cinco níveis, parado e atirando, e no Odin com o APK novo (instalado em 16/12, 09:52), atirando pelo controle embutido. O Normal ficou idêntico. Widescreen e MSU-1 não têm relação: a cena terminou com eles ligados.
  - Para testes no Odin: `sendevent /dev/input/event7` (o controle embutido, "Xbox Wireless Controller"; 304 = A, 305 = B, 307 = X, 308 = Y) aperta botões que o jogo vê. O `input gamepad keyevent` chega ao SDL como teclado ("Unknown keycode 96") e o jogo não vê. Save states do desktop carregam no Android (`--load-state` pelo `--es args`).
  - **Trajeto da fase de introdução inteira** (games/mmx1/scripts/pads/intro_full.pad): do boot à fase do Launch Octopus, passando pela cena do Vile e do Zero, sem save state. Rodar com `MMX_RAM_HOLD=0BCF:10 MMX_RAM_HOLD_UNTIL=18900` (vida infinita até o Vile; `MMX_RAM_HOLD_UNTIL` é novo). Marcos no cabeçalho do arquivo. Feito pela busca de scratch/vile/r2 (route3.py: trechos de 240 quadros, táticas de 720 quando o X fica preso, retrocesso quando tudo cai), conferido byte a byte em $0000-$1FFF contra os 41 save states do caminho.
  - Trajetos feitos encadeando save states: depois de `--load-state N`, o primeiro quadro rodado é o N+1. Uma tecla marcada no próprio quadro N nunca valeu na busca, mas vale quando o trajeto roda do boot; ao juntar os trechos, as teclas que começam na borda passam a começar em N+1. Era isso (e as teclas da primeira abelha, que não tinham sido gravadas) que fazia o route.pad antigo se perder depois do quadro 4820.
  - Fase de introdução, para quem for roteirizar: três abelhas travam a câmera (ficar parado e atirar para a direita); no fim da pista um transporte solta motos sem parar e a câmera só solta depois de atirar nelas virado para a esquerda; o Vile chega no quadro ~19900 do trajeto (música $23, luta $24, Zero $25).

- **Widescreen, retorno do Odin (16/12/2026)**:
  - Voadores do começo da introdução com gráficos trocados: os inimigos surgiam S px antes do evento que carrega os gráficos deles e ficavam com base de tiles 0. O disparo dos eventos de carga ($83FDD3, gancho em $83FDE1) agora vem S px antes também. Ver "Gráficos dos inimigos" em docs/context/mmx1-widescreen.md.
  - Tela de pausa com a margem direita verde: com $1F24 diferente de zero as duas margens ficam pretas.
  - $83FDD3 entrou em `[recomp.exclude]`; o gen foi refeito (414 rotinas). Intro com `--recomp on --fibers on --compare 5`: 0 divergências em 9000 quadros, 16 de lag. ctest 5/5. APK instalado no Odin.
  - Depuração: `MMX_PPU_DUMP=arquivo` (com `MMX_PPU_INFO=quadro`) grava VRAM, CGRAM e OAM crus.

- **Itens da fase no widescreen (16/12/2026, pedido do usuário)**: na margem direita, espelhando a barra de vida, um emblema para cada item que falta na fase (coração, sub-tanque, peça da armadura), no estilo do emblema do X da HUD (arte própria, cores de 5 bits da HUD, desenhada na imagem larga). Jogando e na pausa vale a fase atual ($1F7A); na seleção de fases, a do cursor. Some na luta com chefe e quando nada falta. Opção `mmx1.widescreen.items` (padrão on, só com widescreen), no menu Melhorias > Itens da fase, nos três idiomas. Código em games/mmx1/src/mmx1_items.c; gancho novo `snes_frame_set_overlay` no backend (também nos quadros de 120 fps, com o brilho da PPU). A tabela fase → bits saiu das listas de objetos de cada fase e do código da ROM (docs/context/mmx1-widescreen.md, "Itens da fase"). Conferido no desktop nas fases 2, 4, 5, 7 e 8, na seleção (cursor nos chefes, no centro), na pausa, com a barra do chefe, com tudo pego, no quadro de 120 fps e ligando e desligando pelo `--option-at`. ctest 5/5. O emulador não muda (só a imagem de saída).

- **Retorno do Odin, fase do Armored Armadillo (16/12/2026)**: cinco problemas relatados; os quatro primeiros corrigidos no desktop, o quinto com uma melhoria nova.
  - Carrinho com espinhos não matava inimigos: era a dificuldade (Muito fácil). O dano 3x do carrinho dava a volta na conta de 8 bits e o inimigo ficava vivo. O dano novo agora para na vida do inimigo (mmx1_diff.c; docs/context/mmx1-dificuldade.md).
  - Porta da sala do chefe "bugada" ao passar: o evento de gráficos adiantado S px pelo widescreen carregava o chefe por cima da porta. Com a câmera travada o evento não é mais adiantado (mmx1_wide.c). As "duas portas" na margem são do mapa (cada porta tem 32 px; o 4:3 mostra metade).
  - Margem preta na sala do chefe: o mapa acaba ali. O fork do PPU agora preenche, plano por plano, as colunas vazias da margem com o espelho do cenário ao lado (`ppu_wide_set_fill`), só em sala travada (janela da câmera de até 64 px ou barra de vida de chefe, $1F0E).
  - As três correções (porta, lado direito, tela da arma) valem para todas as fases e foram conferidas nas salas de chefe das oito (tabela em docs/context/mmx1-widescreen.md, "Salas de chefe nas oito fases"): Launch Octopus precisou do preenchimento por plano (a água do BG2 continuava); Flame Mammoth e Storm Eagle têm salas que rolam e ficavam com tarja preta, resolvido pela regra da barra de chefe. Boomer Kuwanger não alcançado (fase vertical, câmera já travada na horizontal).
  - Tela da arma nova quebrada no widescreen: $00D3 = $0A com $00D4 >= 4 conta como fora da fase (margens pretas, sem itens).
  - Lentidão no carrinho: o widescreen aumenta (11 para 47 quadros perdidos no primeiro passeio, mais objetos vivos). Melhoria nova **Sem lentidão** (`mmx1.overclock`, padrão off, menu Melhorias, três idiomas): overclock 3x da CPU emulada em backends/snes/snes_overclock.c, com o laço de espera do X1 em tempo normal. 47 para 0 quadros perdidos; custo de 2 a 6% na emulação no PC (docs/context/mmx1-lentidao.md).
  - Save states novos em scratch/states (fora do git): armadillo_start_3699 (fase 3 antes do READY), armadillo_cp1 e armadillo_cp2 (checkpoints 1 e 2: `$1F81` posto antes de uma morte forçada pelo y do X) e armadillo_dead_6800 (chefe vencido).
  - Arte do jogo nos emblemas dos itens: pesquisado, não feito. Os gráficos estão em pacotes comprimidos da ROM (formato e pacotes candidatos em docs/context/mmx1-widescreen.md, "Itens da fase"); falta a montagem e a paleta, que exigem ver o item de verdade numa fase.
  - Conferido: ctest 5/5; intro com `--recomp on --fibers on --compare 5` até o 3000, 0 divergências (melhorias desligadas); a introdução com widescreen dá os mesmos gráficos de inimigos de antes.

- **Salvamento automático e save state (16/12/2026, pedido do usuário)**: decidido com ele que o salvamento guarda só o progresso da senha e carregar volta à seleção de fases; carregar fica no menu de pausa; save state com um lugar só.
  - `mmx1.autosave` (padrão off, menu Melhorias, três idiomas), em games/mmx1/src/mmx1_save.c: grava corações, sub-tanques, armadura, chefes vencidos e introdução quando mudam durante o jogo ($00D1 = 2), em `mmx1-progresso.txt` na pasta de dados; se o novo não tem tudo o que o arquivo tinha (jogo novo), o anterior vira .bak.
  - "Carregar jogo salvo" (menu de pausa): reinicia o console e, por ganchos que só agem com o carregamento armado, encurta a abertura e segue o caminho da senha aceita, escrevendo o progresso como o decodificador da senha ($80F234). Seleção de fases em uns 130 quadros. Detalhes em docs/context/mmx1-salvamento.md.
  - "Salvar estado" e "Carregar estado" (menu, F5 e F8): `mmx1-estado.sav` mais um byte do MSU-1. Só com `--recomp off` e sem `--compare`.
  - Disquete no canto superior direito ao gravar (core/ui/save_icon.c, arte própria, desenhado por cima da imagem do jogo).
  - Variáveis de teste: `MMX_SAVE_PATH`, `MMX_STATE_DIR`, `MMX_SAVE_LOAD`, `MMX_STATE_AT`, `MMX_MENU_TEST=N` (docs/build.md).
  - Conferido: carregar do boot e no meio da fase (widescreen e sem lentidão ligados), RAM igual à da senha; gravar ao mudar o progresso (por `MMX_RAM_POKE`); .bak; estado salvo e carregado no meio da apresentação do chefe; disquete na janela; menu em pt, en e es. ctest 5/5; intro com `--recomp on --fibers on --compare 5` até o 3000, 0 divergências.

- **Segundo retorno do Odin na fase do Armored Armadillo (16/12/2026, prints em scratch/odin_shots/armadillo2)**: opções do Odin: widescreen, Muito fácil, Sem lentidão, 120 fps, CRT. Detalhes em docs/context/mmx1-widescreen.md.
  - Tela "YOU GET" com uma faixa preta de 16 px cortando o X: a linha extra do widescreen gravava colunas vazias do mapa no meio da tela (o jogo monta essa tela com o carregador de linhas da fase). Com $D3 = $0A e $D4 >= 4 as cargas a mais não rodam.
  - Corredor do chefe com céu e mata nas margens: além das portas ficam salas com gráficos de outro trecho. Com uma porta (fila $1628, id 7) em cada beira da sala travada, tarja preta além da folha de fora (`door_bars`).
  - **Trava achada no teste**: no checkpoint 2, a primeira rolagem depois do READY carregava a margem inteira junto com as linhas e estourava a fila de cópias para a VRAM ($7EF000/$00A5, limite $0800; o NMI entra num laço sem fim). Toda carga a mais do widescreen tem orçamento agora; nas oito fases e na introdução só a carga inicial da margem fica dividida em dois quadros.
  - Tela de senha depois de game over ($D2 = $0A) com o fundo verde nas margens: só $D2 = 4 conta como jogo.
  - Conferido: tela da arma, corredor e entrada na sala do chefe (armadillo_cp2), senha do game over; ctest 5/5; intro com `--recomp on --fibers on --compare 5` até o 3000, 0 divergências. APK gerado (16/12, 16:35), não instalado.
  - Print de 15:51: engano do usuário (ignorar).
  - Item 2 (15:52, terra de 16 px sobre o trilho na mina): a segunda linha extra do widescreen terminava em câmera & ~15 + 336 e a tela larga vai até câmera + 326; com a câmera parada em x & 15 >= 10 e subindo ou descendo mais de uns 32 px, a última coluna da direita ficava com tiles velhos, que depois rolavam para o meio da tela. A linha extra agora vai um metatile além. Achado com scratch/ws5/stale/check.py (mesmo trajeto com extra 71 e 96, tilemap comparado na área visível do 71; precisa do despejo da VRAM descrito em scratch/ws5/stale/LEIA.txt): aparecia nas fases 4 e 5 e num trajeto de pulos na fase 3; depois da correção, 0 nos oito stageN.pad.
  - Item 3 (15:53, vala do segundo robô de perfuração): a queda para a seção de baixo leva a câmera de x 7936 a 256 sem o jogo recarregar nada, e a margem ficava com a área de antes; e o preenchimento em espelho (para o fim do mapa) valia em toda sala travada e mostrava água. Agora um salto de câmera de mais de 64 px recarrega a margem (só se a carga da camada rodou até 8 quadros antes, contados por $0B9E: na fase 1 o "salto" depois do READY punha um bloco azul no céu) e o espelho vale só na sala do chefe (`boss_room`). Reproduzido com scratch/ws5/arm/s5120.sav e scratch/ws5/r.pad; a área original da tela fica igual pixel a pixel ao jogo sem widescreen.
  - Item 4 (lentidão depois de mudar uma opção): provável som arrastado, porque o anel de áudio esvazia com o menu aberto e o controle de taxa (até 2%) toca mais devagar por alguns segundos. `audio_resync()` completa o anel com silêncio ao fechar o menu. Não conferido no Odin; falta o usuário dizer se era o jogo ou o som.
  - Conferido de novo: ctest 5/5; intro com `--recomp on --fibers on --compare 5` até o 3000, 0 divergências. APK novo (16/12, 17:52) instalado no Odin.

- **Retorno do Odin, fase do Chill Penguin (17/12/2026, print de 16/12 20:47 em scratch/odin_shots/penguin)**: com widescreen, onde a fase desce ou sobe, a câmera não acompanhava (descendo, o X morria como num buraco; subindo, sumia por cima). Opções do Odin: widescreen, Muito fácil, Sem lentidão, 120 fps, CRT, MSU-1.
  - Causa: os limites da câmera de cada seção mudam por objetos gatilho ($81F6AB, caixa por fase); eles surgem pela lista da fase como os inimigos (S px antes, com widescreen) e em $81F722 se apagam se a caixa sai de câmera - 64 a câmera + 320. Essa checagem não era uma das seis de "objeto na tela?": o gatilho se apagava no quadro em que nascia. Ganchos em $81F72B e $81F731 alargam a janela S px de cada lado; $81F722 entrou em `[recomp.exclude]` e o gen foi refeito (413 rotinas). Detalhes em docs/context/mmx1-widescreen.md, "Gatilhos de câmera".
  - Reproduzido no stage8.pad (sem widescreen o alvo de baixo vai de 1024 para 1280 em x ~1575; com, ficava 1024 e o X morria). Depois da correção a câmera desce, também com Muito fácil e Sem lentidão. Nos oito stageN.pad nenhum gatilho some ao nascer com widescreen. O trecho do print (paredes de tijolo, mais adiante) não foi alcançado: o trajeto para numa parede em x 2776.
  - Depuração nova: `MMX_PC_TRACE` (docs/build.md). Achado com uma vigia de escrita temporária no snes.c do LakeSnes (desfeita).
  - Conferido: ctest 5/5; intro até o 3000 e fase 8 do 3114 ao 7540 com `--recomp on --fibers on --compare 5`, 0 divergências. APK (17/12, 09:30) instalado no Odin.
  - Segundo print (17/12, 10:11): corredor do chefe com as portas inteiras e o cenário de fora nas margens. A tarja do corredor sumia quando o X entrava pela porta: a de trás deixa de ser objeto depois de fechar. `door_bars` lembra a porta de cada beira enquanto os limites forem os mesmos (docs/context/mmx1-widescreen.md, "Corredor antes do chefe"). Estados novos: scratch/states/penguin_cp1.sav (4700), penguin_cp2.sav (4840) e penguin_corridor_door.sav (5380). ctest 5/5; APK (17/12, 10:19) instalado no Odin.
- **Retorno do Odin, fase do Storm Eagle (17/12/2026, prints em scratch/odin_shots/eagle)**: faixa de céu "bugando" com as nuvens e um pedaço de cenário solto no começo da luta. Com o BG2 no modo 12 ($1E89: a fase move as nuvens e o BG2 é um mapa fixo, que o jogo nunca carrega por colunas) as cargas a mais do widescreen gravavam no BG2 pedaços de outra parte do mapa. Agora não carregam nada no BG2 nesse modo (docs/context/mmx1-widescreen.md, "BG2 fixo"). A anotação antiga de que as manchas da arena eram do original estava errada (o teste desligava o widescreen no meio do jogo, com o lixo já no tilemap). Conferido na subida das nuvens (checkpoint 1) e na arena até o começo da luta (checkpoint 2), com estados feitos sem widescreen. O bloco solto do print não foi visto aqui; deve ser o mesmo lixo. ctest 5/5; APK (17/12, 11:22) instalado no Odin.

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
- intro_full.pad foi feito e conferido só com as melhorias desligadas. Com widescreen ou outra dificuldade o jogo muda (objetos vivos na margem, inimigos morrendo antes) e o trajeto pode se perder.
- Os trajetos das fases dos chefes cobrem só o começo de cada uma (cerca de 4.000 quadros correndo para a direita); nenhum chega ao chefe.
- Widescreen: três nascimentos de objetos (criados por outros objetos) ainda acontecem na margem. Os eventos de carga de gráficos disparam S px antes; um inimigo do trecho anterior ainda na margem esquerda pode aparecer com os gráficos novos (não visto). Sala de chefe não vista com widescreen. Com ele ligado o jogo muda (objetos ficam vivos na margem) e os trajetos gravados deixam de valer.
- 120 fps: não foi visto numa tela de 120 Hz (a tela de teste é de 59 Hz). Os sprites são casados pela entrada do OAM; um objeto que troca de entrada entre dois quadros acompanha só a rolagem.
- HUD nas bordas com widescreen: a barra do chefe não foi vista numa luta de verdade.
- Sem lentidão (overclock): o último passeio de carrinho do Armored Armadillo não foi medido (sem trajeto até lá com widescreen). Com ele ligado, os trajetos gravados deixam de valer (as telas carregam mais cedo).
- Preenchimento do fim do mapa (widescreen): visto nas salas de chefe das oito fases (Kuwanger só pela regra); fases do Sigma não vistas.
- Salvamento automático: nenhuma coleta de item de verdade foi vista gravando (os trajetos não pegam itens; o teste mudou a RAM). MSU-1 depois de carregar o estado não testado com pacote. Sem F5/F8 no Android (só o menu).
- Itens da fase: não visto no Odin nem numa fase jogada até pegar um item (os testes apagam os bits com `MMX_RAM_POKE`). Na saída da seleção de fases os emblemas somem no primeiro quadro do escurecimento, sem fade (o cursor deixa de existir). O Hadouken (cápsula da fase 3) não entra.
- Mods: testados com patches e faixas sintéticos; falta um pacote MSU-1 completo e uma tradução publicada. A instalação de um .zip pelo seletor foi conferida no Odin (extraiu, moveu e já escolheu o pacote). Zip só no Android.
- MSU-1: a numeração foi conferida com um pacote real em 14 das 33 músicas. Chefes, vinhetas (fase concluída, arma nova), fases da Sigma e final não foram vistos; seguem a mesma regra, mas sem conferência. A $10 (abertura) fica no SPC: nenhuma faixa bateu com clareza. Não foi ouvido no Odin.
- Android: no Odin 2 Portal o jogo roda (fibers AArch64, 120 fps medido pelo painel). Som e controle embutido funcionam pelo relato do usuário. Os 120 fps corrigidos ainda não foram vistos pelo usuário; o widescreen mostrou um defeito pequeno de tiles na margem da mina (quadro 4900 do stage3.pad). Os botões de toque cobrem um pouco da imagem do jogo (L, R, MENU, Select e Start são translúcidos). Sem "Voltar ao hub", "Sair do jogo" fecha o app.
- Desempenho: a emulação (LakeSnes) leva de 8 a 10 ms por quadro nesta máquina. Com 120 fps há mais um desenho da PPU por quadro; num celular mais fraco pode não sobrar tempo. Não medido em aparelho.
- 42 alvos de chamada não podem ser analisados pelo `--call-width` (pilha manipulada, salto indireto) e são supostos preservando o M/X.
- O --record precisa do ffmpeg no PATH, o que não foi verificado.

## Decisões tomadas

As cinco decisões técnicas de 14/12/2026 estão na seção "Decisões técnicas" de docs/context/projeto.md: execução híbrida, validação por quadro lógico, fibers para o escalonador, contribuições upstream e diferencial em relação ao mstan.

## Próximo passo

0. Câmera nas descidas e subidas com widescreen (Chill Penguin) corrigida (commit a0a1f4a, no GitHub, junto com o segundo retorno do Armored Armadillo); APK de 17/12, 09:30 instalado no Odin. Falta o usuário conferir no trecho do print e seguir jogando.
   Segundo retorno da fase do Armored Armadillo corrigido (ver Feito), sem commit; APK de 17:52 instalado no Odin. Falta o usuário testar no Odin (itens 2, 3 e 4) e dizer se a lentidão depois do menu era do jogo ou do som.
   Commit 70fc6d3 e APK instalado no Odin em 16/12/2026, 15:30. O usuário vai jogar o X1 até o final (rumo à v0.9 beta): esperar o relato e corrigir o que quebrar. Conferir nele o salvamento automático com um item de verdade (disquete e "Carregar jogo salvo"), as salas de chefe e o último passeio de carrinho com "Sem lentidão".
   Retorno do Odin da fase do Armored Armadillo: correções feitas no desktop (ver Feito), APK gerado; falta instalar no Odin (com o aval do usuário) e ele conferir, com "Sem lentidão" ligado, o último passeio de carrinho, que não foi medido aqui. Depois, seguir jogando até o fim.
   Arte do jogo nos emblemas: o único caminho dentro das regras é ler da ROM do usuário ao abrir o jogo (nada no repositório). Procurado na internet em 16/12: só sprites extraídos (Spriters Resource, arte da Capcom) e corações genéricos CC0; nenhuma arte de fã com licença. O usuário preferiu gastar o tempo no salvamento: fica para depois.
   Itens da fase no widescreen: APK instalado no Odin em 16/12, 12:32; o usuário gostou dos ícones e pediu a arte do jogo.
   Trava na cena do Vile: corrigida (ver Feito). Falta o usuário jogar a fase de introdução de novo no Odin com o APK novo.
   - Rodar o intro_full.pad com `--recomp on --fibers on --compare 5`: os quadros 9000 a 25600 (resto da fase, Vile, Zero, fim de fase e começo da fase do Launch Octopus) nunca passaram pelo comparador.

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
