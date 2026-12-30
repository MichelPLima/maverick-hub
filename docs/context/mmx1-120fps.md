# X1: 120 fps (quadro do meio)

Opção `video.interpolation` ("120 fps", padrão off). Só entra em telas de
100 Hz ou mais, ou com vsync desligado.

## Como funciona

O fork do PPU (backends/snes/lakesnes/ppu.c, "Segunda mudança") grava, em cada
quadro, os registradores de cada linha e o OAM visto na linha 1. Depois do
quadro N, `ppu_interp_render` redesenha numa cópia da PPU um quadro entre o
N-1 e o N: a rolagem de cada plano anda metade da diferença entre os dois, e
cada sprite do quadro N volta metade do quanto andou. Os gráficos (VRAM,
paletas e pose dos sprites) são os do quadro N.

Para saber quanto cada sprite andou é preciso o par dele no quadro anterior. O
jogo muda a ordem das entradas do OAM de um quadro para outro, então o par é
procurado pelo desenho (tile, paleta, prioridade, espelhos e tamanho iguais),
o mais perto, até 24 px. Sem par, o sprite anda como o vizinho com par mais
perto (até 32 px) ou fica parado.

## X embaralhado no quadro do meio (17/12/2026)

Relato do Odin: o X "piscando" no corredor do Sting Chameleon (entre as duas
portas do chefe). Opções do Odin: widescreen, Muito fácil, Sem lentidão,
120 fps, CRT. Reproduzido com scratch/states/chameleon_corridor_6000.sav (fase
2, checkpoint 2, câmera travada em 7680) andando para a esquerda: nos quadros
do meio as peças do X saíam trocadas de lugar. O fundo liso do corredor só
deixa mais visível; acontece em qualquer lugar.

Duas causas, uma em cima da outra:

1. O X1 grava cada pose do X nos mesmos tiles da VRAM. O tile $0D, por
   exemplo, está em (+5, 0) do X num quadro e em (-11, -24) no seguinte (pose
   nova, outra parte do corpo). O casamento pelo desenho aceita esse par (está
   dentro de 24 px) e a peça anda metade de um deslocamento que não existiu.
2. Com "Sem lentidão" (CPU 3x), o jogo roda a lógica do quadro seguinte
   inteira ainda dentro do vblank: quando a PPU vai desenhar o quadro, a RAM e
   o OAM sombra já são do próximo. Sem overclock o quadro do meio saía certo
   neste trecho; com ele, embaralhado.

Correção (games/common/mmx_motion.c e mmx_sprites.c, comuns ao X2, com os
ganchos do X1 em mmx1_sprites.c; ligado junto com o 120 fps):

- ganchos de leitura em $80D6A7, $80D764 e $80D765 (a rotina que desenha os
  sprites de cada objeto, a mesma do brilho) anotam, para cada entrada do OAM
  sombra, o objeto dono, o conteúdo da entrada e a posição do objeto na tela
  naquele momento (+5 e +8 menos a câmera $1E4D/$1E50; as quatro peças do X
  têm a mesma posição);
- duas gerações dessa tabela: vale a que bate com o OAM que a PPU recebeu, e a
  posição é a anotada no desenho, não a da RAM de agora;
- no começo de cada quadro (`SNES_FRAME_HOOK_MOTION`), o movimento de cada
  entrada é a posição do dono menos a do quadro anterior (objeto novo, outro
  tipo na vaga ou mais de 32 px: parado), entregue à PPU por
  `ppu_interp_set_motion`. A entrada com movimento dado não procura par; as
  outras (HUD, o que não passa por $80D6A7) seguem o casamento pelo desenho.

A causa 2 também afetava o brilho, a aura da carga e o rastro do dash
(mmx_glow.c usa a mesma tabela de donos): com "Sem lentidão", no corredor,
nenhuma entrada do X casava na maior parte dos quadros. O brilho também usa
duas gerações agora. Os centros das luzes e o rastro ainda leem a posição da
RAM no fim do quadro, que com overclock pode estar um quadro adiantada (no
dash, uns 3 px).

Conferido: quadros do meio do corredor com as opções do Odin (pose certa,
deslocada entre os dois quadros normais) e na fase 2 com inimigos; com t = 1
o quadro do meio sai idêntico ao normal; o jogo não muda (100 dumps de RAM e a
captura iguais, tudo desligado contra 120 fps, brilho, aura e rastro ligados;
e com overclock, com e sem o movimento). `MMX_MOTION_OFF=1` volta ao casamento
pelo desenho (teste).

## Quadro do meio repetido em movimento lento (30/12/2026)

Relato do usuário: com 120 fps ligado, a tela marca 120 Hz mas a fluidez não
parece real. Conferido no Odin 2 Portal e no PC.

**A cadência está certa.** X1 a X4 em janela no Odin, com as opções do usuário,
10 s de cada (`dumpsys SurfaceFlinger --latency`): 118,6 imagens por segundo, cada
uma em exatamente uma atualização da tela, nenhuma perdida. O painel mostra
JOGO 59, IMAGEM 118 e TELA 118. JOGO perto de 60 é o esperado: a lógica não acelera.
IMAGEM conta as imagens mandadas para a tela, não as que mudaram.

**O conteúdo não.** O quadro do meio só anda em pixels inteiros do jogo. Num passo
de 1 pixel, metade é 0,5, e o arredondamento (`interp_sprites` e
`ppu_interp_render` no ppu.c, `half` no mmx4_view.c) põe o meio na posição do quadro
anterior ou do novo. O passo do X andando no SNES é de cerca de 1,45 pixel, ou
seja, alterna entre 1 e 2. Medido no chão da fase, em trechos de 100 quadros:

| Trecho | Passo médio | Quadros do meio com o chão no mesmo lugar |
|---|---|---|
| X1, intro, andando | 1,45 px | 55% |
| X1, intro, andando e pulando | 1,37 px | 63% |
| X2, intro, a pé | 1,49 px | 59% |
| X2, intro, de moto | 6,00 px | 0% |
| X3, Blast Hornet | 1,57 px | 51% |
| X4, Sky Lagoon (dois trechos) | 1,92 e 1,97 px | 9% e 3% |

No X4 o chão anda 2 pixels por quadro e o meio sai certo, mas o fundo, que anda 1,
repete. Além de repetir, o passo fica desigual: 0, 1, 1, 1 em vez de 0,7 sempre.

Correção proposta, ainda não feita: desenhar o quadro do meio com posição de fração
de pixel (a tela de 1080 linhas tem mais de 4 pixels para cada um do jogo).
