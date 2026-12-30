# Maverick Hub — contexto do projeto

## O que é

O Maverick Hub é um app Android que reúne recompilações estáticas de Mega Man X1 a X6. Recompilação estática significa traduzir o código de máquina do jogo original para C antes da execução e compilar como programa nativo, mantendo o hardware de vídeo e som simulado por um runtime. Não é emulação (não interpreta a ROM em tempo real) e não é decomp manual (não reescreve o jogo à mão em C legível).

Cada jogo ganha melhorias opcionais. O visual e o comportamento originais continuam sempre disponíveis.

## Escopo

Fase 1, SNES: X1, X2, X3. CPU 65816. X1 não usa chip especial. X2 e X3 usam o coprocessador Cx4.
Fase 2, PS1: X4, X5, X6. CPU MIPS R3000. Exige um segundo recompilador e um segundo runtime (GPU, SPU, CD-XA).
Fora do escopo por enquanto: X7 (PS2, 3D) e X8 (PS2/PC, 3D). Reavaliar o X8 depois que X1–X6 estiverem prontos.

## Regras legais

O repositório nunca contém ROM, imagem de disco, BIOS, código gerado a partir da ROM ou arte extraída dos jogos. O usuário fornece a ROM, o app confere o SHA-256 e gera ou carrega o código localmente.
Arte nova (HUD, menus) é original. Não usar material da Legacy Collection nem de outros jogos da Capcom.
Só código MIT, ISC ou zlib pode ser reaproveitado. O resto pode ser lido como referência, mas não copiado. Isso inclui os projetos do mstan (mstan/snesrecomp, megamanxsnesrecomp, MegaManX2Recomp etc.), que hoje usam a PolyForm Noncommercial 1.0.0 (verificado em 14/12/2026).
Anotações de terceiros só entram depois de conferida a licença. O bogaa/dizProjects (arquivos do DiztinGUIsh do X1 ao X4) não declara licença nenhuma: o repositório não tem LICENSE e o README não fala do assunto (conferido em 14/12/2026). O material do X1 vem em parte da desmontagem em texto do GoldS. Então ele serve só como referência de leitura, como os projetos do mstan, e não entra no repositório nem no build.
O projeto é gratuito e de código aberto.

## Dependências e licenças

sp00nznet/snesrecomp, MIT. Base do runtime SNES: PPU, SPC700 com DSP, DMA/HDMA, mapeamentos de cartucho, estrutura de registradores do 65816, kit de operações, tabela de despacho JSR/JSL e ferramentas (disassembler, crawler do call graph). Também traz o modo "timed", em que a ROM original roda na CPU do LakeSnes e as rotinas recompiladas vão substituindo trechos, com validação lockstep, e o autogen.py, um gerador 65816 → C que converte rotinas inteiras, mas recusa algumas construções (TXS, troca de pilha, larguras de M/X conflitantes). Não traz Cx4 nem Android. Está em alpha e sem versões: o submódulo fica fixado num commit.
LakeSnes, MIT. Vem dentro do snesrecomp acima.
ares, ISC. Fonte da emulação do Cx4 no nível de instrução.
PlayStation: o console (backends/psx) e o recompilador (tools/recompiler/psx_recomp.py) são próprios, com BIOS em alto nível. De terceiros há só a tabela de interpolação do som, do psxe (MIT, em third_party/NOTICES.md). Os projetos com outras licenças (sozud/mmx4, AGPL-3.0; RetroPortingToolKit/psxrecomp, PolyForm Noncommercial) serviram só de leitura.
JaCzekanski/ps1-tests, MIT. Testes de hardware do PlayStation, baixados à parte e rodados por tests/psx/ps1_tests.py; não entram no repositório.
snesrev/zelda3 e snesrev/smw, MIT. Referência de como estruturar runtime, widescreen e configuração de um port de SNES.
SDL2, zlib. Janela, input e áudio em desktop e Android.
Evitar snes9x: a licença proíbe uso comercial e complica a redistribuição.

## Arquitetura

O hub é dividido em quatro camadas.

core: tudo que é comum a todos os jogos. Launcher, seleção e verificação de ROM, opções, renderização (escala, filtros, widescreen, overlay de HUD em resolução nativa, interpolação para 120 fps), áudio com MSU-1, input (touch e gamepad) e save.
backends: o runtime de cada console. snes primeiro, psx depois.
games: um módulo por jogo, mais games/common, com o que serve aos jogos do mesmo motor (`mmx_*` para o X1, o X2 e o X3; `xps_*` para o X4, o X5 e o X6). Contém a configuração do recompilador (hash da ROM, pontos de entrada, mapa de funções, modos M/X da CPU), os hooks de melhorias e a pasta gen com o C gerado, que nunca vai para o git.
platform: desktop para desenvolver e depurar, android para o produto final.

Fluxo de execução: o usuário escolhe a ROM, o hub verifica o hash, gera ou carrega o código do jogo, o backend inicializa o hardware simulado, o código recompilado roda e o core desenha o quadro aplicando widescreen, filtros e overlay.

## Desafios técnicos conhecidos

Flags M e X do 65816: o tamanho do acumulador e dos registradores de índice muda em tempo de execução. O recompilador precisa saber o modo em cada instrução. Quando a análise estática não resolver, usar anotações por jogo.
Saltos indiretos e tabelas de ponteiros: precisam ser resolvidos para gerar as chamadas. Os casos que sobrarem caem num interpretador de fallback.
Código executado só por NMI ou IRQ.
Escalonador de tarefas do X1: a lógica de jogo roda em tarefas cooperativas que trocam de pilha ($808100/$80810C guardam o S e saltam para o escalonador em $8080B9). Rotinas que passam por ele não viram funções C comuns.
Widescreen: os inimigos surgem e somem conforme a borda da tela de 256 pixels, as fases têm travas de câmera e os gráficos podem não estar carregados fora da área original. Cada jogo precisa de hooks específicos.
120 fps: a lógica do jogo é presa a 60 Hz. O caminho é interpolar posições de sprites e câmera entre quadros lógicos, e não acelerar a lógica.
MSU-1: interceptar os comandos de música enviados ao APU e tocar faixas PCM fornecidas pelo usuário no lugar.

## Decisões técnicas (14/12/2026)

Estas decisões tomam como referência os ports do snesrev (zelda3, smw) e os recomps do mstan.

1. Execução híbrida. O jogo roda no modo "timed" do snesrecomp: a ROM original roda na CPU do LakeSnes e as rotinas recompiladas substituem trechos por endereço. A cobertura cresce aos poucos; o que não foi recompilado continua no interpretador. É o mesmo caminho do mstan (interpretador primeiro, código compilado como otimização).
2. Critério de validação: estado ao fim de cada quadro lógico, como no zelda3 e no smw. A ROM original roda em paralelo, e WRAM, VRAM, OAM e CGRAM são comparadas depois do NMI. Ciclo exato não é exigido. É assim que se aplica a regra de "comparar memória e quadro a quadro": a comparação é por quadro lógico do jogo, não por pixel no mesmo instante de relógio. A validação lockstep por rotina continua como teste de unidade, ignorando os endereços que o NMI escreve.
3. Escalonador do X1 com fibers: cada tarefa do jogo ganha uma pilha nativa, e o yield ($808100/$80810C) vira uma troca de fiber em C. A troca de contexto precisa ser portável para x64 e arm64, porque o bionic do Android não tem ucontext. Pode ser código próprio ou uma biblioteca MIT, ISC ou zlib.
4. Upstream. Propor ao sp00nznet/snesrecomp um validador ciente de NMI e um limite maior que 256 rotinas. Enquanto isso, o filtro do projeto usa o critério estrito: só entram rotinas sem falha e sem chamada pulada.
5. Diferencial em relação ao megamanxsnesrecomp do mstan, que já cobre o X1 com widescreen e netplay: hub Android, cobertura de X1 a X6 e licença aberta.

## Melhorias previstas (todas opcionais)

Widescreen real 16:9 e 16:10.
Modo 120 fps por interpolação.
MSU-1 com faixas remasterizadas fornecidas pelo usuário.
Filtros: pixel perfect, CRT, scanlines.
HUD redesenhado em alta resolução: tentado e retirado em 15/12/2026 (sem o rosto do X, as versões ficaram genéricas; ver docs/context/mmx1-hud.md).
Roda de armas e uso de sub-tank por atalho, sem pausar: feito nos três do SNES em 24/12/2026, no X4 em 29/12/2026 e no X5 em 30/12/2026 (docs/context/roda-de-armas.md).
Save em arquivo no lugar das senhas do X1–X3, mais save states: feito. Desde 24/12/2026, seis lugares e rebobinar (docs/context/mmx1-salvamento.md). O X4 e o X5 gravam o progresso num arquivo próprio e têm também o memory card.
Treino de chefes: feito nos três do SNES em 24/12/2026 e, com o X e com o Zero, no X4 em 29/12/2026 e no X5 em 30/12/2026 (docs/context/treino-de-chefes.md).
Modo Original / Remaster no hub, remapear botões e vibração: feitos em 24/12/2026 (docs/context/modo-e-controles.md).
Rastreador de upgrades por fase: feito no X1 em 16/12/2026, dentro do widescreen (os itens que faltam na fase aparecem na margem; docs/context/mmx1-widescreen.md, "Itens da fase"); no X2 e no X3 em 24/12/2026.
Remoção do limite de sprites por linha (fim do flicker).
Carregamento rápido: só no X4 e no X5, onde as telas de carga vêm do disco (docs/context/mmx4-motor.md).
Remoção do slowdown: feita nos três jogos do SNES. Desde 24/12/2026 já vem ligada e fora do menu (decisão do usuário); `mmxN.slowdown = on` volta ao original.
Controles touch personalizáveis.

## Definição da V1 (15/12/2026)

A V1 é o X1 completo dentro do hub, no Android, com estas melhorias prontas: widescreen, 120 fps, MSU-1 e filtros (a HUD redesenhada saiu em 15/12/2026, por decisão do usuário). Todas continuam opcionais e começam desligadas, como manda a regra das melhorias. Sem elas, o projeto seria só mais um recomp. As fases 1 a 4 abaixo formam a V1. A ordem de trabalho pode intercalar as fases: as melhorias não dependem de cobertura completa de código nativo, porque a execução é híbrida.

Fica fora da V1: save em arquivo no lugar das senhas, roda de armas por atalho, remoção do flicker e controles touch personalizáveis (um layout touch fixo basta). Esses itens entram depois.

## Fases

1. X1 no desktop, sem melhorias, dando boot até a tela de título.
2. X1 jogável do início ao fim no desktop, conferido contra um emulador de referência.
3. X1 no Android.
4. Melhorias do X1: widescreen, MSU-1, filtros, 120 fps e o hub. Com isso fecha a V1. O save em arquivo fica para depois.
5. Cx4 e X2. (Em 24/12/2026 o X2 roda no desktop com as melhorias do X1; falta jogar no Odin. Ver docs/context/mmx2-motor.md.)
6. X3. (Em 24/12/2026 roda no desktop com todas as melhorias do X1; falta jogar no Odin. Ver docs/context/mmx3-motor.md.)
7. Backend PS1 e X4, X5, X6. (Em 29/12/2026 o backend existe e o X4 roda no desktop e no emulador do Android, com as melhorias; falta jogar no Odin. Em 30/12/2026 o X5 roda no desktop com as mesmas melhorias, no disco original e com o mod Tweaks; falta jogar no Odin. O X6 abre no hub com o modo Corrigido, ainda sem as outras melhorias. Ver docs/context/mmx4-motor.md, mmx5-motor.md e mmx6-motor.md.)
