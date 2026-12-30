# X5: motor, mod Tweaks e ganchos das melhorias

Estado em 30/12/2026. Disco base: Mega Man X5 (USA), SLUS-01334,
games/mmx5/config/rom.toml. O console é o do X4 (docs/context/mmx4-motor.md, "O
console") e o motor do jogo também: mesmas estruturas, em outros endereços e com
algumas diferenças. O que serve aos dois está em `games/common/xps*`, guiado por uma
tabela de endereços de cada jogo; em `games/mmx5/src` fica só o que é dele.

Tudo aqui vale para o disco original e para o mod **Mega Man X5 Tweaks**, do
acediez, na versão 1.0 RC3 (26/12/2026). O que muda com o mod está dito em cada
parte. Os endereços foram achados com o psx-run e lendo o código do disco do usuário.

## O código do jogo

- O executável (`SLUS_013.34`) carrega em 0x80010000 e tem código de 0x80011DC8 a
  0x8006FAB8. Ao contrário do X4, ele não é tudo: `ROCK_X5.BIN` traz 59 overlays,
  pedaços que o jogo carrega por cima uns dos outros. Os de 0x00 a 0x27 (fases e
  telas) vão para 0x800EE970, e os de 0x28 a 0x3A (história), para 0x800FA000.
- O recompilador traduz todos: 14.985 rotinas e 457.381 instruções, contando as do
  mod. Uma rotina igual em mais de um lugar sai uma vez só.
- Cada rotina leva o CRC-32 do que traduz. `psx_gen` escolhe, com o jogo rodando, a
  que bate com a RAM, e refaz a escolha quando o CD escreve por cima do código.

## O mod Tweaks

Ele chega como um xdelta do disco inteiro. O hub monta o disco modificado uma vez,
num arquivo só com o que mudou (`<dados do usuário>/cache/mmx5.disc`, 145 MB), e o
`.bin` do usuário fica intacto (docs/context/mods.md, "Jogos em disco").

- Ele muda o executável, os overlays e acrescenta `ROCK_X5T.BIN`, com oito overlays
  em 0x801FA800, 0x801F8400 e 0x801FA000. A tabela deles fica em 0x80011900.
- **Outra versão do mod** também roda. As rotinas que ela mudar não batem com
  nenhuma das conhecidas e vão para o interpretador, e o gancho de uma melhoria em
  cima de uma delas sai (`psx_gen_drop_hooks`). Para voltar a ter tudo nativo, é
  gerar o código de novo com o xdelta novo (docs/build.md, seção 6).
- As opções do mod ficam no menu dele e são gravadas por ele no memory card.

O que ele muda e que as melhorias tiveram que levar em conta:

| O que | Onde se vê aqui |
|---|---|
| o fim do desenho de cada quadrado desvia para uma rotina que passa alguns para a frente do jogador | `front_tiles`, em mmx5_engine.c |
| barras e molduras do HUD são postas sem passar pela rotina das peças | o lado do HUD sai da posição de cada peça (xps_view.c) |
| o Zero não troca de arma: cada técnica tem o golpe dela | a roda dele só tem os tanques |
| roda própria no analógico direito, com o controle em modo analógico | ver "Roda de armas" |
| outra conta de nível e de vida dos chefes | o treino usa a dele |
| um terceiro ponto de retorno no Training | games/mmx5/scripts/compare.py |

## Variáveis

`engine_obj`, em 0x800D1C00:

| Desloc. | O que é |
|---|---|
| +0 | estado (tabela abaixo); +1, 0 com a fase em andamento e sem pausa |
| +0xC, +0xD | fase e trecho |
| +0x1C | jogo travado (cena, diálogo, entrada do chefe) |
| +0x1D | ponto de retorno |
| +0x1F | HUD na tela |
| +0x20, +0x24, +0x25 | objeto do chefe; barra dele ligada; retrato |
| +0x44 | personagem: 0 X, 1 Zero |
| +0x45 | vidas |
| +0x47, +0x48 | vida máxima do X e do Zero |
| +0x49 | armadura em uso: 0 nenhuma, 1 Fourth, 2 Falcon, 3 Gaea, 4 Ultimate |
| +0x4B | tem a Ultimate |
| +0x4C | chefes vencidos, que são as armas, na ordem das fases |
| +0x53, +0x54 | energia de arma máxima do X e do Zero |
| +0x76 a +0x78 | sub-tanques (bit 7: tem) e tanque das armas |
| +0x7E (u16) | tanques: 0x1000 e 0x2000 sub-tanques, 0x4000 o das armas, 0x8000 o das vidas |
| +0x80 (u32) | corações: 16 bits de vida e 16 de energia de arma |
| +0xA0 | dificuldade do menu do jogo |
| +0xA1 | peças das armaduras |
| +0xA2 | vida com que o chefe começa |
| +0xAA, +0xAB | patente do X e do Zero (0 é a mais alta; um jogo novo tem 5 e 3) |
| +0xAC (u32) | tempo que falta para a colisão, em quadros (16 horas no começo) |
| +0xC0 | nível do chefe |
| +0x194 | cenas da história que faltam mostrar |

Estados (+0): 0 reinício, 3 base, 4 escolha de fase, 7 carrega os dados do
personagem, 8 carrega a fase, 9 começa, 0xA jogando, 0xB e 0xC fim de fase, 0xE tela
de salvar, 0x12 escolha de peça, 0x13 e 0x14 cenas.

Fases: 0 Opening, 1 Grizzly Slash, 2 Dark Dizzy, 3 Duff McWhalen, 4 Mattrex, 5 Squid
Adler, 6 Izzy Glow, 7 Axle the Red, 8 The Skiver, 9 e 10 Dynamo, 11 cenas, 12 Zero
Space 4, 13 a 15 telas de escolha, 16 a 18 Zero Space 1 a 3, 22 Training.

Quantos pontos de retorno há nos dois trechos de cada fase está em
games/mmx5/scripts/compare.py. Pedir um que não existe trava ou arrasta o jogo: os
limites da câmera saem de lixo. Na fase 12, os pontos 2 a 9 são as salas de revanche.

**Ir para uma fase**: com o jogo já numa fase ou na base, escrever personagem, fase e
trecho e, de uma vez, 7 no estado (palavra de 32 bits em +0). O jogo zera o ponto de
retorno ao pedir a fase e só o lê no fim da carga: ele tem que ser escrito a cada
quadro até o estado virar 0xA.

**O cenário é carregado aos poucos.** Em várias fases (0, 1, 3, 7, 8 e parte da 2 e da
4) os gráficos dos trechos adiantados só entram na VRAM quando se passa por certos
gatilhos. Um salto direto para o ponto do chefe mostra quadrados embaralhados, e
morrer lá não conserta. Por isso o treino não usa essas fases.

Outros:

| Endereço | O que é |
|---|---|
| 0x8009A420 | contador de quadros de jogo; +4 (s8) o escurecimento da tela |
| 0x8009A428 | demonstração: o título liga e um jogo novo desliga; esconde o HUD e as dicas |
| 0x800D1F28 | o que roda antes das fases: +0 tela (0 filme, 1 título, 7 fim de jogo), +1 passo, +0xA escolha |
| 0x80070C54 | progresso do "Continue", no formato do memory card |
| 0x8006FAE4 | botões escolhidos no jogo (16 x u16) |
| 0x80072EAC | [fase][2] listas de objetos de cada trecho, registros de 8 bytes |
| 0x8009A1F8 | três camadas de 0x54 bytes; x em +0xA, y em +0xE, camada mãe em +0x52 |
| 0x800D1DC0, 0x800D1E70 | a moto e a armadura de combate; vida em +0x5C |

### Progresso (bloco de 0x154 bytes)

mmx5_start.h tem os lugares que as melhorias usam. O jogo o monta em 0x8001CF5C e o lê
em 0x8001CC34. O X e o Zero dividem o mesmo.

### Jogador (0x8009A0A0)

Como no X4: x em +0xA, y em +0xE, vida em +0x5C, botões em +0x7C e +0x80, arma em
+0x93, carga em +0x9B e +0x9C. Diferente dele: a energia das armas são nove u16 em
+0xA8, com o máximo em +0x148; armas em +0xC9 (um bit por arma); entrada travada em
+0xD3; veículo em +0xD5 (-1 moto, -2 armadura de combate); vírus em +0xFB; peças em
+0xFC. A ação em +5 diz o Giga Attack: 0x22, 0x24 e 0x25 (armaduras) e 0x3A (Zero).

Armas do X: 1 Crescent Shot, 2 Dark Hold, 3 Goo Shaver, 4 Ground Fire, 5 Tri-Thunder, 6
F-Laser, 7 Spike Ball, 8 Wing Spiral. O Zero, no original, escolhe entre 1 Dark Hold, 2
C-Flasher e 3 Twin Dream.

### Objetos

Os campos do começo são os do X4.

| Endereço | Quantos x tamanho | O que é |
|---|---|---|
| 0x80092090 | 48 x 0x9C | inimigos e chefes; tipo 47, energias e itens soltos |
| 0x800942A8 | 2 x 0x50 | brilho da carga em volta do X |
| 0x80094398 | 96 x 0x70 | explosões, poeira, brilhos |
| 0x80096D98 | 32 x 0x9C | tiros dos inimigos |
| 0x80098120 | 32 x 0x9C | tiros e golpes do jogador |
| 0x8009E7A0 | 96 x 0x30 | gatilhos e efeitos de fase, nunca desenhados |
| 0x8009F9A0 | 64 x 0x60 | figuras sem textura: raios, luzes, faixas |
| 0x800C6A10 | 64 x 0xA4 | plataformas, portas |
| 0x800D1F40 | 128 x 0x60 | diversos |

## Imagem e widescreen

games/common/xps_view.c e xps_wide.c, com a tabela de mmx5_engine.c. É o que está em
mmx4-motor.md, "Imagem" e "Widescreen", e mais:

- 17 páginas de quadrados por camada, e um segundo banco de paletas (0x40);
- camadas presas a outra: a rolagem é a soma das duas;
- **surgimento**: os inimigos contam quantas vezes entraram e saíram do alcance, e isso
  decide se voltam a nascer. A saída é contada pela tela larga;
- **fundo de uma tela só** (`backdrop`): as cúpulas que giram nas salas de Zero Space 4
  são quatro desenhos de 320 pixels, e a cúpula que sai por um lado entra pelo outro.
  Nas margens a tela se repete.

## Dificuldade

mmx5_diff.c, com os níveis de docs/context/mmx1-dificuldade.md e a conta de
games/common/xps_diff.c.

| Rotina | O que faz |
|---|---|
| 0x80031670 | dano no jogador, já com a dificuldade do jogo, a armadura e as peças |
| 0x800317B8 | encostou em algo que machuca; montado, o dano sai da vida do veículo |
| 0x80031F60 | um tiro do jogador acertou um objeto |

A opção do hub soma com a dificuldade do menu do jogo. O vírus fica como no original.

## Roda de armas

games/common/xps_wheel.c, com o que é do X5 em mmx5_wheel.c. A troca é a do jogo: a
rotina que lê os botões (0x8003DD3C no X, 0x8003DB8C no Zero) recebe "próxima arma" com
só a arma pedida disponível. O X tem as oito armas; o Zero, as três dele no original e só
os tanques no Tweaks. A letra no lugar do buster é desenhada aqui, porque o emblema do
HUD muda de lugar com o mod.

O Tweaks tem uma roda dele no analógico direito. Com a do hub desligada, a alavanca e o
R3 chegam ao jogo, e a dele funciona. Com a do hub ligada, o jogo vê a alavanca parada, e
vale só a do hub.

## Do liga até uma fase

mmx5_start.c: pula o filme, escreve o progresso em 0x80070C54 e põe o jogo no passo do
"Continue". Com um destino, troca a fase assim que a base começa. O título deixa ligada a
chave de demonstração, que é desligada aqui. É usado pelo salvamento automático e pelo
treino.

O salvamento automático (mmx5_save.c) grava quando o jogo guarda o progresso, no fim de
cada fase, e quando um item permanente é pego.

## Treino de chefes

mmx5_training.c. As lutas são as da revanche, na fase 12: cada sala é um ponto de
retorno (o do chefe é a fase dele mais um), com gráficos próprios, e a luta começa
sozinha. O estado é guardado quando a barra do chefe começa a encher, para a nova
tentativa não esperar a apresentação dele.

O nível e a vida do chefe saem de 0x80024548: a0 negativo dá o nível máximo (96, com 127
de vida), que é o da revanche; a0 = 1 faz a conta pelas armas, pelo tempo e pela patente.

- **Completo**: a revanche do fim do jogo, com a Fourth Armor (ou o Zero), a vida máxima
  e todas as armas. No Tweaks, que não usa o nível máximo ali, o chefe fica no nível 9 com
  64 de vida.
- **Sem itens**: a luta de quem escolhe esse chefe primeiro (nível 1), com as armas.

## Vibração

mmx5_rumble.c diz quais tiros são carregados e quais ações são o Giga Attack. O resto é
games/common/xps_rumble.c.

## Aprimoramentos visuais

games/common/xps_glow.c, com os códigos de mmx4-motor.md, "Aprimoramentos visuais". Em
mmx5_glow.c estão:

- os objetos que são luz, por reserva e tipo. O catálogo foi feito andando pelas fases, nos
  dois discos, com `psx-run --objects`: o mod não acrescenta tipos;
- 26 regras de cenário que brilha, por fase, trecho, camada e paleta;
- `k_near`: as camadas que andam junto com a 0.

## O que não se aplica

- **Sprites sem limite**, **MSU-1**, **Sem lentidão** e **Itens da fase**: como no X4.
- **Rastro do dash**: o jogo já desenha o dele.

## Comparação

`games/mmx5/scripts/compare.py` roda o código gerado e o interpretador lado a lado e
exige o mesmo estado em todos os quadros. Em 30/12/2026, 0 divergências:

| Disco | O que rodou |
|---|---|
| original e Tweaks | 19 trechos de fase com o X e 19 com o Zero, 2.151 quadros cada |
| Tweaks com o X, original com o Zero | o último ponto de retorno dos 19 trechos |
| original com o Zero, Tweaks com o X | as oito salas de revanche, 3.301 quadros cada |
| original e Tweaks | três partidas de botões ao acaso desde o começo |

Isso prova que a tradução é fiel ao interpretador daqui. Falta a comparação com um
emulador de fora, como no X4, e ninguém jogou o X5 até o fim aqui.
