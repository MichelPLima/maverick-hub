# MMX Recomp Hub — contexto do projeto

## O que é

Um app Android que reúne recompilações estáticas de Mega Man X1 a X6. Recompilação estática significa traduzir o código de máquina do jogo original para C antes da execução e compilar como programa nativo, mantendo o hardware de vídeo e som simulado por um runtime. Não é emulação (não interpreta a ROM em tempo real) e não é decomp manual (não reescreve o jogo à mão em C legível).

Cada jogo ganha melhorias opcionais. O visual e o comportamento originais continuam sempre disponíveis.

## Escopo

Fase 1, SNES: X1, X2, X3. CPU 65816. X1 não usa chip especial. X2 e X3 usam o coprocessador Cx4.
Fase 2, PS1: X4, X5, X6. CPU MIPS R3000. Exige um segundo recompilador e um segundo runtime (GPU, SPU, CD-XA).
Fora do escopo por enquanto: X7 (PS2, 3D) e X8 (PS2/PC, 3D). Reavaliar o X8 depois que X1–X6 estiverem prontos.

## Regras legais

O repositório nunca contém ROM, imagem de disco, BIOS, código gerado a partir da ROM ou arte extraída dos jogos. O usuário fornece a ROM, o app confere o SHA-256 e gera ou carrega o código localmente.
Arte nova (HUD, menus) é original. Não usar material da Legacy Collection nem de outros jogos da Capcom.
O código de projetos sem licença declarada (por exemplo mstan/snesrecomp e os MegaManX*Recomp do mstan) pode ser lido como referência, mas não copiado.
O projeto é gratuito e de código aberto.

## Dependências e licenças

sp00nznet/snesrecomp, MIT. Base do runtime SNES: PPU, SPC700 com DSP, DMA/HDMA, mapeamentos de cartucho, estrutura de registradores do 65816, kit de operações, tabela de despacho JSR/JSL e ferramentas (disassembler, crawler do call graph). Também traz o modo "timed", em que a ROM original roda na CPU do LakeSnes e as rotinas recompiladas vão substituindo trechos, com validação lockstep, e o autogen.py, um gerador 65816 → C que converte rotinas inteiras, mas recusa algumas construções (TXS, troca de pilha, larguras de M/X conflitantes). Não traz Cx4 nem Android. Está em alpha e sem versões: o submódulo fica fixado num commit.
LakeSnes, MIT. Vem dentro do snesrecomp acima.
ares, ISC. Fonte da emulação do Cx4 no nível de instrução.
snesrev/zelda3 e snesrev/smw, MIT. Referência de como estruturar runtime, widescreen e configuração de um port de SNES.
SDL2, zlib. Janela, input e áudio em desktop e Android.
Evitar snes9x: a licença proíbe uso comercial e complica a redistribuição.

## Arquitetura

O hub é dividido em quatro camadas.

core: tudo que é comum a todos os jogos. Launcher, seleção e verificação de ROM, opções, renderização (escala, filtros, widescreen, overlay de HUD em resolução nativa, interpolação para 120 fps), áudio com MSU-1, input (touch e gamepad) e save.
backends: o runtime de cada console. snes primeiro, psx depois.
games: um módulo por jogo. Contém a configuração do recompilador (hash da ROM, pontos de entrada, mapa de funções, modos M/X da CPU), os hooks de melhorias e a pasta gen com o C gerado, que nunca vai para o git.
platform: desktop para desenvolver e depurar, android para o produto final.

Fluxo de execução: o usuário escolhe a ROM, o hub verifica o hash, gera ou carrega o código do jogo, o backend inicializa o hardware simulado, o código recompilado roda e o core desenha o quadro aplicando widescreen, filtros e overlay.

## Desafios técnicos conhecidos

Flags M e X do 65816: o tamanho do acumulador e dos registradores de índice muda em tempo de execução. O recompilador precisa saber o modo em cada instrução. Quando a análise estática não resolver, usar anotações por jogo.
Saltos indiretos e tabelas de ponteiros: precisam ser resolvidos para gerar as chamadas. Os casos que sobrarem caem num interpretador de fallback.
Código executado só por NMI ou IRQ.
Widescreen: os inimigos surgem e somem conforme a borda da tela de 256 pixels, as fases têm travas de câmera e os gráficos podem não estar carregados fora da área original. Cada jogo precisa de hooks específicos.
120 fps: a lógica do jogo é presa a 60 Hz. O caminho é interpolar posições de sprites e câmera entre quadros lógicos, e não acelerar a lógica.
MSU-1: interceptar os comandos de música enviados ao APU e tocar faixas PCM fornecidas pelo usuário no lugar.

## Melhorias previstas (todas opcionais)

Widescreen real 16:9 e 16:10.
Modo 120 fps por interpolação.
MSU-1 com faixas remasterizadas fornecidas pelo usuário.
Filtros: pixel perfect, CRT, scanlines.
HUD redesenhado em alta resolução: barra de vida com animação suave, energia da arma e sub-tanks sempre visíveis, HP numérico opcional.
Roda de armas e uso de sub-tank por atalho, sem pausar.
Save em arquivo no lugar das senhas do X1–X3, mais save states.
Rastreador de upgrades por fase.
Remoção do limite de sprites por linha (fim do flicker).
Remoção opcional do slowdown do X2 e do X3.
Controles touch personalizáveis.

## Fases

1. X1 no desktop, sem melhorias, dando boot até a tela de título.
2. X1 jogável do início ao fim no desktop, conferido contra um emulador de referência.
3. X1 no Android.
4. Melhorias do X1: widescreen, save, HUD, MSU-1, filtros, 120 fps.
5. Cx4 e X2.
6. X3.
7. Backend PS1 e X4, X5, X6.
