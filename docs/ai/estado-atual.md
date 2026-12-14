# Estado atual

Fase: 1 (X1 no desktop até a tela de título). A meta de boot até o título foi atingida, e o código recompilado já roda até no gameplay. O que ainda falta na fase 1 está em "Próximo passo".

## Feito

- ROM base do X1: Mega Man X (USA) (Rev 1), arquivo .sfc sem header, 1.572.864 bytes, SHA-256 B8F70A6E7FB93819F79693578887E2C11E196BDF1AC6DDC7CB924B1AD0BE2D32. A cópia local fica em roms/ (fora do git) e o hash está em games/mmx1/config/rom.toml.
- Repositório git iniciado. O trabalho está na branch fase1-rom-verify (a main tem só o commit inicial).
- Build de desktop com CMake e o compilador da Microsoft (Ferramentas de Build do VS 2022). O passo a passo completo, inclusive o ciclo de geração, está em docs/build.md. O SDL2 2.32.10 fica em deps/, fora do git.
- core/util/sha256 (implementação própria) e core/launcher/rom_verify. CLI em tools/rom-verify. Testes no CTest passam, inclusive com a ROM real.
- third_party/snesrecomp é submódulo (MIT, com LakeSnes). Compila sem alterações.
- Executável mmx1 (games/mmx1/src/main.c): confere a ROM e roda no modo "timed" do snesrecomp.
  - Opções: --profile N, --recomp off|validate|on, --recomp-range a:b.
  - Rotinas recompiladas substituem as originais por endereço; o resto roda na CPU emulada.
- tools/recompiler/build_gen.py faz profile → lista → autogen.py do snesrecomp → games/mmx1/gen (fora do git). As exclusões são:
  - rotinas que alcançam o escalonador de tarefas (yield em games/mmx1/config/recomp.toml);
  - exclusões manuais;
  - com --validated, tudo o que não passou na validação lockstep.
- games/mmx1/scripts/pad_intro.sh: entrada reproduzível do boot até a fase de introdução.

## Resultado atual (profiles de boot, demo automática e fase de introdução)

- O profile tem 317 rotinas distintas; 265 foram geradas pelo autogen.
- O conjunto final tem 111 rotinas, que passam na validação lockstep em todas as chamadas até o quadro 5000 (com SNESRECOMP_VALIDATE_MAX alto): nenhuma falha e nenhuma chamada pulada.
- No modo on, com essas 111, o jogo vai do boot ao gameplay na fase de introdução sem travar: 168.103 chamadas desviadas para código recompilado em 9.000 quadros. Em vários quadros a imagem é idêntica à do modo off (por exemplo, a tela de título no quadro 1500 e o quadro 6000 da fase).

## Descobertas sobre o X1

- $808100 e $80810C são o yield do escalonador cooperativo de tarefas. Eles guardam o S da tarefa (TSC / STA $34,x) e saltam para $8080B9; o laço do escalonador passa por $808097. A lógica de jogo roda em tarefas que trocam de pilha, e essa é a maior barreira para recompilar o X1.
- $81825D e $80DE40 também chegam ao escalonador, mas por caminhos que a análise estática não segue. Foram achados em execução.
- O handler de NMI fica em $808168 e chama $8083D9. Juntos, escrevem em $0B9E (INC, contador de quadros), $0BA0, $2100, $212C, $212D, $4200, $4207 e $4209.
- O validador do snesrecomp compara a cópia nativa, que roda sem NMI, com a execução original, que pode sofrer NMI no meio. Por isso aparecem falsos positivos: o primeiro byte divergente é sempre $0B9E ou $0BA0. Em seis rotinas, conferi todos os bytes divergentes da primeira falha e todos vêm do NMI. Outras quatro ($80D2DE, $80D43A, $80D76A, $8199D3) mostram a mesma assinatura em poucas chamadas, mas ficaram de fora pelo critério estrito.
- Rotinas que caem no interpretador de fallback no meio (chamadas "puladas" na validação) não são conferidas e já congelaram o jogo no modo on: $819435 no menu do título e $818ADD na fase. O critério estrito as exclui.
- $819435 compara $809E5F com $818544 e liga o bit 7 de $1F9E. Pode ser uma checagem de integridade ou anticópia.
- O crawler estático (callgraph.py) só alcança 70 funções, cerca de 0,1% da ROM. O profiler em tempo de execução é que acha as rotinas.

## Quebrado ou em aberto

- Deriva de tempo no modo on: o código gerado usa custos de ciclo estimados, então a sequência anda alguns quadros adiantada ou atrasada em relação à ROM original. Pela decisão 2 do projeto.md, isso deixou de ser critério de falha: a comparação passa a ser por quadro lógico. Falta implementar esse comparador.
- Os falsos positivos de NMI no validador por rotina derrubam rotinas provavelmente corretas ($80D2DE, $80D43A, $80D76A, $8199D3 e as seis do boot).
- O validador aceita no máximo 256 rotinas por execução (s_val[256] no snesrecomp).
- O --record precisa do ffmpeg no PATH, o que não foi verificado.

## Decisões tomadas

As cinco decisões técnicas de 14/12/2026 estão na seção "Decisões técnicas" de docs/context/projeto.md: execução híbrida, validação por quadro lógico, fibers para o escalonador, contribuições upstream e diferencial em relação ao mstan.

## Próximo passo

1. Fibers para o escalonador do X1. Detalhes nas subetapas abaixo.
   a. Ler o escalonador com o disassembler (tools/disasm65816.py do snesrecomp): o laço em $808097/$8080B9, as tabelas por tarefa em $30,x e $34,x (S guardado) e o índice da tarefa atual em $A0. Registrar em docs/context/mmx1-escalonador.md como as tarefas são criadas, retomadas e encerradas.
   b. Escolher a troca de contexto: código próprio em assembly para x64 (MSVC precisa de .asm separado, porque não tem asm inline em x64) e arm64, ou uma biblioteca MIT, ISC ou zlib. Confirmar a licença antes de adotar.
   c. Implementar em backends/snes ou core (é reaproveitável no X2 e no X3) e ligar no mmx1 atrás de uma opção. O padrão continua sendo o escalonador no interpretador.
   d. Tirar os yields de [recomp].yield à medida que as tarefas passarem a rodar como fibers, e repetir o ciclo de docs/build.md.
2. Comparador por quadro lógico (decisão 2): rodar a ROM original em paralelo e comparar WRAM, VRAM, OAM e CGRAM depois de cada NMI, com uma lista de endereços ignorados. Ver como o snesrev/zelda3 faz (MIT).
3. Preparar as duas propostas ao snesrecomp (validador ciente de NMI e limite maior que 256). Não abrir PR sem confirmação do usuário.
4. Conferir a licença das anotações do dizProjects para o X1.
5. Ampliar a cobertura com mais trajetos de profile (outras fases, menus, passwords).
6. Investigar $819435 e $818ADD: por que funcionam na CPU emulada e quebram no código gerado com fallback.

## Pendências de decisão

- Definir o nome final do projeto.
