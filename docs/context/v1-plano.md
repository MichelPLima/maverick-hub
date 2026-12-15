# Plano da V1

A V1 é o X1 completo dentro do hub, no Android, com widescreen, 120 fps, MSU-1 e filtros (ver "Definição da V1" em projeto.md). A HUD redesenhada saiu da V1 em 15/12/2026, a pedido do usuário (docs/context/mmx1-hud.md). Toda melhoria fica atrás de uma opção e começa desligada.

## Situação em 15/12/2026

| Item | Situação |
|---|---|
| Apresentação própria (host, vídeo, áudio, entrada, opções) | feito no desktop e no Android |
| Filtros | feito |
| Menu de opções e hub | feito, com a identidade visual do Maverick Hub (core/ui/theme) e engrenagem de opções em cada jogo do hub; falta "Voltar ao hub" dentro do jogo |
| MSU-1 | feito; falta a tabela de músicas de todas as fases (docs/context/mmx1-som.md) |
| HUD | HUD alternativa retirada (15/12/2026); a original vai para as bordas no widescreen (docs/context/mmx1-hud.md) |
| Widescreen | feito, com tarja além dos limites da câmera (docs/context/mmx1-widescreen.md); falta testar todas as fases e uma sala de chefe |
| 120 fps | feito; não visto numa tela de 120 Hz |
| Android | APK compila (arm64-v8a e x86_64) e roda no emulador x86_64: hub, seletor de arquivos, controles de toque, jogo com recomp e fibers (docs/android.md); no Odin 2 Portal (arm64) o hub já roda; falta o jogo no aparelho |

## Arquitetura de apresentação

O snesrecomp traz janela, áudio, entrada e menu próprios (platform_sdl.c, ImGui com SDL_Renderer). Eles não servem para a V1: o SDL_Renderer não roda shaders, então não há como fazer filtros CRT, HUD em resolução nativa nem 120 fps. Por isso o projeto tem a sua própria camada de apresentação, e o snesrecomp roda em modo headless por baixo, só como hardware simulado.

| Peça | Onde | O que faz |
|---|---|---|
| Host | core/host | Janela SDL2, contexto OpenGL 3.3 core (desktop) ou OpenGL ES 3.0 (Android), eventos e ritmo de quadros. |
| Vídeo | core/video | Recebe a imagem do jogo em RGBA, de largura variável (256 ou mais com widescreen), aplica o filtro escolhido com shader e desenha as camadas de cima (HUD, menus). |
| Áudio | core/audio | Abre o dispositivo a 48 kHz, reamostra a saída do SPC (32.040 Hz) e mistura com as faixas do MSU-1. |
| Entrada | core/input | Teclado e gamepad para os botões do SNES, mais as teclas de atalho do hub. |
| Opções | core/options | Arquivo de texto chave=valor. Ausente quer dizer o padrão, que é o jogo original. |
| Quadro SNES | backends/snes/snes_frame | Roda um quadro do LakeSnes (no lugar de snesrecomp_realframe_end), extrai a imagem e as amostras. |

Os shaders são escritos para o subconjunto comum entre GLSL 330 e GLSL ES 300. O cabeçalho (#version, precisão) é acrescentado em tempo de execução.

## Melhorias

### Filtros
Os modos são:
- pixel perfect: escala inteira, vizinho mais próximo;
- esticado: vizinho mais próximo, preenchendo a tela na proporção certa;
- suave: bilinear nítido, inteiro mais interpolação na borda;
- scanlines;
- CRT: máscara de fósforo, scanlines com brilho e curvatura leve.

A proporção pode ser 8:7 (pixel quadrado) ou 4:3 (a de uma TV). Os shaders são escritos no projeto. Os do libretro não entram, porque a maioria é GPL.

### Widescreen
O PPU do LakeSnes desenha pixel a pixel, de x = 0 a 255. O plano é ter um fork do ppu.c (MIT) em backends/snes, com o aviso de licença, que desenha de x = -E a 256 + E:
- os planos de fundo já calculam x + scroll, então só precisam da faixa maior;
- os sprites precisam de um buffer de linha maior e de usar o X de 9 bits com sinal até a borda nova;
- as janelas são estendidas pela coluna da borda.

O CMake troca o ppu.c da biblioteca lakesnes_hw pelo fork, e a estrutura Ppu continua a mesma, para que os save states sigam valendo.

O jogo também precisa de ganchos próprios do X1 em games/mmx1:
- a câmera e as travas de câmera;
- o surgimento e o sumiço dos inimigos pela borda de 256;
- a área em que os objetos são desenhados;
- o que fazer onde a fase não tem gráfico, que é tarja ou espelho da borda.

Os endereços saem do estudo da ROM.

### HUD (retirada da V1 em 15/12/2026)
Plano original, abandonado depois de duas versões (docs/context/mmx1-hud.md). A HUD era desenhada pelo core em resolução nativa, por cima do jogo, a partir da RAM do X1:
- HP atual e máximo do X;
- energia da arma;
- arma equipada;
- sub-tanks;
- HP do chefe.

Os sprites da barra original deixam de ser desenhados (ocultar as entradas de OAM da barra). A arte é original e feita com formas desenhadas pelo código (retângulos, gradientes), sem arte extraída.

### MSU-1
O X1 manda os comandos de música para o SPC pelas portas $2140–$2143. O plano é:
- mapear quais escritas significam "tocar a faixa N", "parar" e "fade";
- quando existir o arquivo PCM da faixa, tocá-lo no mixer e mandar ao SPC o comando de silêncio da música, mantendo os efeitos.

O formato é o PCM padrão do MSU-1: "MSU1" + ponto de loop + 16 bits estéreo a 44,1 kHz. A tabela de faixas fica em games/mmx1/config. As faixas são fornecidas pelo usuário.

### 120 fps
A lógica continua a 60 Hz. Entre dois quadros lógicos, o core desenha um quadro intermediário com as posições interpoladas:
- a rolagem de cada plano;
- a posição dos objetos do jogo, casando as entradas de OAM entre os dois quadros pelo objeto que as gerou.

Para isso o PPU precisa redesenhar o quadro com rolagem e OAM ajustados, então depende do fork do PPU feito para o widescreen. É a melhoria mais arriscada e fica por último.

### Hub
A tela inicial lista X1 a X6. Só o X1 está disponível; os outros aparecem como "em breve". O hub:
- escolhe e confere a ROM, e guarda o caminho;
- tem um menu de opções durante o jogo.

O menu e a fonte são desenhados pelo próprio core, com arte original.

## Ordem de trabalho

1. Camada de apresentação própria no desktop, com o comportamento atual (sem melhorias). Os testes de quadro e os trajetos continuam valendo, porque o modo headless não muda.
2. Filtros.
3. Menu de opções e hub.
4. MSU-1 (estudo dos comandos de som do X1).
5. HUD (estudo da RAM do X1).
6. Fork do PPU com largura variável, depois widescreen com os ganchos do X1.
7. 120 fps.
8. Android: backend de fiber arm64, projeto Gradle e NDK, GLES 3, layout touch fixo.

Em paralelo, a cobertura de gameplay: senha válida ou trajeto até a seleção de fases, depois profiles e bisseção das fases dos chefes.
