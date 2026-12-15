# Som do X1

Estudo de 15/12/2026, feito com rastros por quadro (MMX_SOUND_TRACE, MMX_VOICE_TRACE) e comandos injetados na fila (MMX_SOUND_INJECT), sobre a ROM base do rom.toml. Serve ao MSU-1 (games/mmx1/src/mmx1_msu.c).

## Fila de comandos

O jogo não fala com o SPC na hora: ele põe os comandos numa fila na WRAM, e uma rotina manda um por vez.

| Endereço | Uso |
|---|---|
| `$0B72,x` | comando (x par, 16 entradas, x & $1E) |
| `$0B73,x` | parâmetro |
| `$0BA3` | índice de escrita |
| `$0BA4` | índice de leitura |
| `$7EFFFE` | contador de comandos aceitos pelo SPC (o SPC o devolve em `$2142`) |

Entradas da fila, todas com `SEP #$30`, comando em A e parâmetro em Y:

| Entrada | Comando |
|---|---|
| `$808867` | `$FF` |
| `$80886D` | `$FE` |
| `$808873` | `$F6` |
| `$808879` | `$F0` |
| `$80887F` (JSL) | A |
| `$80888B` | A, com Y = 0 |

Todas terminam no núcleo `$80888F`.

`$808822` manda o próximo comando quando `$2142` é igual a `$7EFFFE`. A escrita nas portas:
- sempre: `$2141` = parâmetro;
- comando `$F0` a `$FD`: `$2142` = 0 e `$2143` = parâmetro;
- comando `$FE` ou `$FF`: `$2142` = 0 e `$2143` = 2;
- por último: `$2140` = comando.

## Músicas

As músicas não são comandos da fila: cada uma é um bloco de dados enviado ao SPC.

| Endereço | Uso |
|---|---|
| `$8086C6` | Envia o bloco A da tabela em `$898000` (3 bytes por entrada). Y é o comando que anuncia o envio: `$F9` para as amostras, `$FA` para a música. No início, a fila é zerada. |
| `$8087A2` (JSL) → `$8087B0` | Toca a música da cena A. `$806B,A` dá o índice na lista `$807B`. O primeiro byte da lista é a música, e o resto é a lista de blocos de amostras (até `$FF`). |
| `$7EFFFD` | Música que está no SPC. |

Os dois caminhos de `$8087B0`:
- **Música diferente da atual**: manda as amostras, grava `$7EFFFD` em `$8087C1` e manda o bloco com `$FA` a partir de `$8087C5`. O SPC começa a tocar sozinho.
- **Mesma música**: põe `$FB` na fila a partir de `$8087D1`, e o SPC recomeça a música.

Músicas identificadas, pelos trajetos de games/mmx1/scripts/pads:

| Música | Onde |
|---|---|
| `$10` | abertura (quadro 328 do boot) |
| `$1F` | tela de título |
| `$11` | fase de introdução |
| `$28` | tela de senha e continue (depois da morte) |

As fases dos chefes, os chefes e as vinhetas ainda não foram vistos. Eles aparecem quando os trajetos chegarem lá.

## Comandos de controle

Testados injetando o comando no quadro 2450 da fase de introdução:

| Comando | Efeito |
|---|---|
| `$F0 nn` | Para a música na hora. Os efeitos seguintes tocam normalmente. O jogo usa `$F0 $01` no boot e `$F0 $C0` no começo das demos. |
| `$F6 nn` | Fade da música. Com `$04` leva uns 100 quadros; `$02` aparece na saída do título. Os efeitos não são afetados. |
| `$F1 00` | Nenhum efeito visível na música. Aparece junto dos fades. |
| `$F7`, `$FE`, `$FF` | Não estudados. `$FE $FF` vem logo depois da abertura e nas demos. |
| `$FB` | Recomeça a música atual (ver `$8087D1`). |

Os comandos abaixo de `$F0` são efeitos sonoros. Por exemplo, `$01`, `$06` e `$07` são o tiro e o pulo da fase de introdução.

## Vozes

A música usa as 8 vozes do DSP. Os efeitos tomam as vozes 0 e 1 enquanto tocam e depois as devolvem à música. Por isso não dá para silenciar a música desligando vozes: o caminho é o `$F0`.

## MSU-1

O módulo mmx1_msu usa ganchos de PC (backends/snes/snes_hooks):
- em `$8087C5` (música nova) e `$8087D1` (recomeço), se existir a faixa PCM da música, desvia para `$808879` com Y = `$A5`. Isso põe `$F0 $A5` na fila: a música do SPC para, e a faixa PCM toca no lugar;
- a leitura da fila depois de cada quadro segue o jogo: `$F6` faz fade da faixa, e um `$F0` que não seja o nosso (parâmetro diferente de `$A5`) para a faixa.

A rotina `$8087B0` está em `[recomp.exclude]`, para que os ganchos continuem passando pela CPU.

As faixas não vêm com o app (são gravações com direitos). Desde o terceiro
retorno do Odin elas entram como mod (docs/context/mods.md): um pacote na
pasta `mods/mmx1`, escolhido em Mods > Músicas. O jeito antigo continua
valendo: o usuário põe os
arquivos PCM do MSU-1 (cabeçalho `MSU1`, 44,1 kHz estéreo de 16 bits, como nos
pacotes da comunidade) em `<dados do usuário>/msu1/mmx1/`, com o nome
`mmx1-<n>.pcm` (`mmx1.msu1.dir` e `mmx1.msu1.prefix` mudam pasta e prefixo):
`%APPDATA%\maverick-hub\msu1\mmx1\` no Windows e
`/sdcard/Android/data/org.maverickhub.app/files/msu1/mmx1/` no Android. Música
sem arquivo toca no SPC, como no original.

O número da faixa é o da música em decimal (`$11` é a faixa 17), e `mmx1.msu1.track.XX` muda isso. Os pacotes de MSU-1 da comunidade usam outra numeração; um mapa para eles depende de conhecer as músicas das fases.

Testado em 15/12/2026 com uma faixa sintética (senoide de 440 Hz) como música `$11`, com e sem `--recomp on --fibers on`:
- a faixa toca a partir do quadro 1863;
- as vozes da música no SPC ficam com envelope zero;
- os efeitos continuam nas vozes 0 e 1;
- os recomeços depois das mortes recomeçam a faixa;
- a música `$28`, sem faixa, volta ao SPC.
