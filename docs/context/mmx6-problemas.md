# X6: problemas do jogo e proposta de reforma

Estudo de 29/12/2026. Objetivo: uma reforma do X6 do nível do Mega Man X5 Tweaks.

**Situação (30/12/2026):** o modo Corrigido está pronto, e o modo Reforma tem as fases, o Nightmare, o resgate e os chefes. Ninguém o jogou ainda: tudo foi provado por robôs e pela memória. As notas "No hub" dizem o que cada um trata; os endereços e os testes estão em docs/context/mmx6-motor.md. O jogador lê o antes e o agora de cada parte no menu do X6, em "O que muda".

No mesmo dia o usuário trouxe a discussão completa do X6 Tweaks no Romhacking.net (PDF de 388 páginas, 1092 mensagens). As referências "nº 583" são o número da mensagem no tópico. Também trouxe a planilha de pesquisa de acediez, de onde saiu a maior parte dos endereços. Do tópico, foram lidas por inteiro as mensagens de acediez até a nº 228 e todas a partir da nº 855; as do meio, só pelos trechos com palavras-chave de fase, crítica e dado técnico. As imagens do PDF não foram vistas.

Como ler a coluna "Certeza":

- **disco**: conferido por nós no disco USA v1.1;
- **fontes**: duas ou mais fontes independentes concordam;
- **relato**: uma fonte só, ou opinião de jogador. Precisa ser reproduzido antes de virar tarefa;
- **conflito**: as fontes se contradizem.

## O que já existe

| Projeto | O que é | O que falta nele |
|---|---|---|
| X5 Tweaks (acediez, 1.0 RC3, 26/12/2026) | Patch do PS1. Trechos novos nas fases, peças de armadura usáveis antes de completar, chefes mais duros, barra de vida do X4, cenas puláveis | É do X5. Serve de régua |
| X6 Tweaks (acediez, 2.6, 09/08/2021, projeto marcado como inativo) | Programa que aplica opções ao disco. Mexe em regras e números: almas, ranks, slots, dano, tempos, Nightmare ligado ou desligado | Quase não mexe em fase (ver abaixo) |
| Mega Man X6 Remake, depois N's Edition (Normalman; 11/2021, última 1.8.6 de 08/2023) | Patch do PS1 montado em cima do X6 Tweaks 2.3. Rebalanceia e ajusta fases (medido abaixo) | Não tem lista de mudanças nem licença. Fases ajustadas, não refeitas |
| MegaManX6Recomp (mstan) | Recompilação para PC, com cerca de 200 opções vindas do X6 Tweaks (com permissão de acediez), widescreen e cooperativo experimentais | As mesmas limitações de conteúdo do X6 Tweaks. Zerar do começo ao fim ainda não foi verificado, segundo o próprio projeto |
| Mega Man X: Viral Nightmare (Cat Yard Games) | Fan game de PC, feito do zero. Fases, chefes, armaduras e Nightmare refeitos. Demo de 02/2026, segunda leva em 05/2026 | Não é o X6 original, e ainda é demo |

### O que o Remake muda, medido

Correção: a primeira versão deste estudo dizia que ninguém tinha mexido nas fases dentro do jogo original. Mexeram. Aplicamos a versão de 2021 numa cópia do disco e comparamos arquivo por arquivo:

- 179 de 2838 telas de cenário mudam (6%), em 17 dos 29 arquivos de fase; são 5188 blocos de 726.528 (0,7%). Como ele parte do X6 Tweaks 2.3, parte disso é do Tweaks, então é um teto;
- nenhuma definição de bloco nova: ele troca blocos por outros da mesma fase (só o arquivo 0x66 tem a imagem dos blocos retocada, em 173 bytes);
- 42 dos 59 overlays mudam, em geral poucas centenas de bytes cada (o que é código e o que é posição de inimigo ou item não foi separado), e 4088 bytes do executável.

Não medimos a 1.8.6. Quem jogou a de 2021 inteira achou a dificuldade consistente, com outro conceito: o continue volta ao começo da fase de propósito (nº 951 a 958).

**A lacuna, então, não é "ninguém mexeu nas fases".** É mais estreita: nenhum projeto levantado refaz o traçado das fases, dá ao jogador controle sobre o Nightmare ou garante por teste que toda fase tem saída. O X6 Tweaks altera quatro trechos: o teto do Amazon Area, o Recycle Lab (teto e portal), os espinhos do Secret Lab 1 e uma plataforma no Secret Lab 2-2.

### O que dizem do X6 Tweaks

A maioria elogia. As ressalvas que se repetem:

- **O problema de raiz são as fases.** Cinco participantes dizem isso com palavras diferentes (nº 335, 372, 401, 855, 908); um pede um editor de fases (nº 1075). Isto agora tem fonte; antes era leitura nossa.
- **Vidas:** recomeçar a fase inteira no continue pune o jogador pelo que é culpa da fase (nº 990). Sugestão: repor as vidas a cada fase. acediez concorda e não chegou a fazer (nº 991).
- **Ajustes que passaram do ponto:** o teto mais longo do Amazon ainda mata, pelo empurrão da mariposa; o recuo no Secret Lab 1 ficou fácil demais (nº 583).
- **O projeto bateu no teto.** acediez ficou sem espaço livre no executável, e cada recurso novo exige tirar outro ou reescrever o carregamento de código (nº 873, 1007, 1013). Mudar fases a fundo está fora do que se dispõe a fazer (nº 991). **No hub esse limite não existe**: o código novo roda fora da memória do jogo.

O Metal Shark Player divide opiniões: uns odeiam, acediez e outros acham uma das poucas fases bem feitas (nº 990, 991). Não mexer nela sem ouvir os dois lados.

## Problemas

### A. O jogo tira coisas do jogador sem volta

| # | Problema | Certeza | X6 Tweaks | No hub |
|---|---|---|---|---|
| A1 | Reploid infectado some para sempre, com o item dele. São 128 Reploids, 40 com item (5 por fase). Um descuido impede os 100%. No X5 eles reapareciam. Um guia chama isto de pior defeito do jogo | disco | resolve | volta quando a fase recomeça |
| A2 | Às vezes o vírus já está ao lado do Reploid: uns 3 s para reagir (Infinity Mijinion é o caso mais citado) | fontes | não | não; com A1, deixou de ser definitivo |
| A3 | Gate's Lab 1: parede de espinhos que o X sem armadura só passa com Jumper ou Ice Burst. Não há aviso | disco; **conflito** sobre a Blade Armor passar | tira espinhos | o X passa sem nada |
| A4 | Gate's Lab 2, segunda parte, rota do X: vão largo demais sem air dash. Shadow Armor depende do Hyper Dash. Só se descobre depois do subchefe | disco (o X sem nada cai); **conflito** nas fontes entre "impossível" e "possível com truque" | põe plataforma | põe plataforma |
| A5 | Dá para ficar preso (Recycle Lab, queda para a cápsula do capacete). Continue devolve ao mesmo lugar; a saída é morrer e escolher Stage Select | fontes | Exit Stage livre | Exit Stage livre |
| A6 | Zero não poderia mais ser liberado depois de vencer todos os Investigadores | relato, e outra fonte sugere o contrário | começar com Zero | não |

### B. Fases

| # | Fase | Problema | Certeza |
|---|---|---|---|
| B1 | Magma Area (Blaze Heatnix) | Cerca de cinco lutas seguidas contra o mesmo subchefe em anel, com magma subindo fora da tela. A fase mais criticada | fontes |
| B2 | Recycle Lab (Metal Shark Player) | Prensas difíceis de ler. Soltar o baixo enquanto agachado mata (**disco**: há vãos de 32 pixels, e em pé o personagem ocupa 38). O agachar automático do X6 Tweaks criou outro erro: a prensa deixa de matar (nº 995). O hub só impede de levantar | disco |
| B3 | Amazon Area (Yammark) | Pulos às cegas para espinhos fora da tela; a mariposa empurra o jogador para eles | fontes |
| B4 | Central Museum (Ground Scaravich) | Salas sorteadas: é preciso repetir a fase para ver tudo. Pedido recorrente: tirar o sorteio (nº 583, 812, 838, 1000) | fontes |
| B5 | Inami Temple (Rainy Turtloid) | Chuva ácida tira vida o tempo todo; os alvos abrem por pouco tempo. Vãos de espinhos da cápsula estreitos demais (nº 583, 941) | fontes |
| B6 | Laser Institute (Shield Sheldon) | Interruptores de laser confusos, caminho de baixo apertado; na área escondida, os Reploids acima do W-Tank são muito difíceis (nº 583) | relato |
| B7 | Weapon Center (Infinity Mijinion) | Reploids ao lado de vírus; Nightmare Dark deixa a fase quase injogável | relato |
| B8 | North Pole (Blizzard Wolfang) | Entrada da rota alternativa sem indicação. Começo hostil, e a Alia sugere uma peça que o jogador ainda não tem (nº 552) | relato |
| B9 | Gate's Lab, rota do Zero | Última prensa baixa demais, exige chute na parede | fontes |

**No hub**, no modo Reforma: B1 a B5 e B9 refeitas; do B6, só os dois Reploids da área escondida. Um robô mostrou que o X sem armadura nem peças atravessa o caminho de baixo do Laser no original, então ele não mudou, e os interruptores também não. O B7 não precisou de mudança própria: o resgate justo e o Dark mais claro tratam das duas queixas. No B2, o ritmo e a força da prensa são os do original, e só o aviso é novo. No B8, as três passagens que pediam o Nightmare Fire ficam abertas, e dois fossos perdem os espinhos.

Resgates e itens presos a um personagem, armadura ou peça (ninguém avisa no jogo): Iso e Yantomi (Amazon), Nina e Dante (North Pole; o Dante carrega o Jumper), grupo da cápsula do Magma Area, Paralla (Weapon Center), Mochi, Matumaru e Taiji (Laser Institute), Mao, Etsu e Yui (Inami), a peça do capacete da Shadow (Recycle Lab) e o Heart Tank do North Pole.

### C. O Nightmare

Visitar uma fase muda outras. O jogo não explica a regra, não mostra qual efeito está ativo e não oferece como tirar, além de visitar outra fase que o substitua. Só há um efeito por fase de cada vez.

| Visitou | Efeito | Aparece em | Como tirar |
|---|---|---|---|
| Amazon Area | Bug | Laser Institute, Magma Area | só o Yammar Option destrói |
| Central Museum | Cube | Recycle Lab, Laser Institute | parte dos blocos quebra; o resto só empurra |
| Weapon Center | Dark | Amazon Area, Inami Temple | nada |
| Magma Area | Fire | North Pole, Weapon Center | Magma Blade ou Shoenzan |
| North Pole | Ice | Recycle Lab | Ice Burst ou Hyoroga |
| Recycle Lab | Iron | Magma Area, Central Museum, Weapon Center | Metal Anchor ou Rakukojin |
| Laser Institute | Mirror | North Pole, Inami Temple | Guard Shell |
| Inami Temple | Rain (vento) | Amazon Area, Central Museum | nada |

Certeza: fontes. O X6 Tweaks só liga ou desliga cada efeito. A ideia é boa e distingue o X6 dos outros jogos, então desligar é o remendo; o melhor é refazer.

Três pistas do tópico:

- Os blocos (Cube, Iron) parecem pensados para se resolver com a arma da fase que os causa, e até ajudam a alcançar lugares, mas o jogo não ensina isso (acediez, nº 553).
- O efeito só deveria aparecer depois que o jogador vence o chefe ou tem a arma que o neutraliza (nº 807, 1028).
- No Dark, baixar a opacidade já deixa a fase jogável.

**No hub**, no modo Reforma: o efeito só aparece com a arma que o enfrenta (ou sempre, ou nunca), dá almas em dobro, e um aviso na escolha de fase e no começo dela diz qual é, de onde vem e com que arma se enfrenta. O Dark ficou mais claro. Não há item nem rota que só existam com um efeito.

### D. Ranks, almas e peças

| Rank | D | C | B | A | SA | GA | PA | UH |
|---|---|---|---|---|---|---|---|---|
| Almas (disco) | 0 | 200 | 300 | 500 | 800 | 1200 | 5000 | 9999 |
| Espaços para peça (disco) | 0 | 0 | 0 | 1 | 2 | 2 | 3 | 4 |

- D1. A tabela de almas está em `0x8006D624` (16 bits, do UH para o C). A documentação do X6 Tweaks fala em 1500 para o GA; **no nosso disco é 1200**.
- D2. As peças resgatadas não servem para nada até o rank A. É a recompensa principal da fase, e chega desligada. **No hub:** um espaço desde o D.
- D3. Do GA ao PA são 3800 almas; do PA ao UH, mais 4999. O jeito prático é repetir o Dynamo, a até 600 por luta: no mínimo 9 lutas só do PA ao UH.
- D4. Almas e rank são separados para X e Zero, o que dobra a repetição.
- D5. Cada resgate dá uma vida; 8 ou 9 vidas é comum, e a vida perde o sentido. Quem fica sem nenhuma recomeça do zero no continue. **No hub:** cada fase começa com no mínimo 2, ou 4 com o EX Tank.
- D6. Peça de armadura só serve com as quatro juntas.

### E. Chefes

- E1. High Max é quase invulnerável, e o jogo não diz como feri-lo. **Disco**: na tabela de dano normal (`0x8007523C`) nenhum dos 80 ataques tira vida: a maioria rebate, o resto acerta com dano 0. Só piscando (`0x800752DC`) ele sofre de 2 a 8. Segundo o tópico, só tiro carregado o faz piscar, e há uma terceira tabela contra a Shadow. A barra de vida dele usa o nível do chefe anterior (erro do original). **No hub** (Reforma): os golpes carregados tiram vida e, com ele aberto, tudo o que rebatia entra.
- E2. Gate só se fere com as próprias esferas; a luta se arrasta (fontes). **No hub** (Reforma): um terço de vida a menos.
- E3. Dificuldade desigual: Scaravich e Yammark fáceis demais, Mijinion muito difícil se for o primeiro (relato; o X6 Tweaks aumentou a vida dos dois primeiros). **No hub** (Reforma): Yammark e Scaravich com cerca de um quinto a mais, Mijinion com um quinto a menos.
- E4. O nível do chefe segue o rank. O Zero Nightmare de nível 4, que dá o Black Zero, é inalcançável: o nível 4 pede rank PA (5000 almas), mas com 3000 a cena que o tira do jogo já acontece (acediez). **No hub** (Reforma): PA com 2000 almas e UH com 4000.
- E5. Nightmare Mother e Nightmare Snake com vida demais (o X6 Tweaks cortou as duas pela metade). **No hub** (Reforma): pouco mais de um terço a menos nas duas.

### F. Controles e personagens

- F1. Técnicas do Zero saem sem querer: Sentsuizan no ar joga o personagem no buraco (**disco**: Cima com ataque, no pulo ou na queda, desce 5 pixels por quadro até o chão, sem volta). O X6 Tweaks mudou os comandos. **No hub:** o comando é o mesmo, e soltar o ataque interrompe.
- F2. A arma especial, no ar, às vezes sai como dash (relato). **No hub:** não se repete; só a Ground Dash vira investida, que é o efeito dela.
- F3. Sabre do X lento.
- F4. Shadow Armor sem air dash e sem armas especiais (fontes).
- F5. O X sem armadura recebe mais dano, justamente na forma com que se joga mais tempo (vem das opções do X6 Tweaks).
- F6. O Guard Shell encostado no inimigo faz qualquer golpe acertar a cada quadro (**disco**: 32 de dano em vez de 4). É um erro que ajuda o jogador, então a correção existe no hub, mas vem desligada.
- F7. Blade Armor: o tiro carregado é mais fraco que o meio carregado, e o sabre carregado, mais fraco que o normal (acediez). **No hub:** o carregado tira sempre pelo menos um ponto a mais.
- F8. Falcon Armor pior que a do X5: o tiro não atravessa e o dash na diagonal foi cortado, embora a animação ainda esteja no jogo (acediez). **No hub:** os dois voltaram.
- F9. Erros menores do original: Rekkoha fora do relatório da missão, ícones de Speedster e Hyper Dash trocados, nível da Illumina errado ao carregar o jogo, cor errada no pé do Zero numa cena. **No hub:** os três primeiros; o do pé não tem dado que diga onde é.

### G. Texto, som e ritmo

- G1. Tradução inglesa muito ruim. Não há versão em português do estúdio.
- G2. Falas cortadas na versão americana: tela de título, entrada dos chefes, aviso de chefe e vida baixa. **No hub:** voltaram, menos a do aviso ("Warning"), que só existe no protótipo e não está no disco.
- G3. Chamadas da Alia no meio da fase; texto lento nas cenas.
- G4. "Now Loading" frequente. **No hub:** carregamento rápido, a mesma opção do X4 e do X5.
- G5. Lentidão na entrada do Wolfang (escurecimento com diálogo; nº 447, 727) e nos fundos dos Giga Attacks (nº 728). **No hub:** a entrada do Wolfang já não perde quadros; nos Giga Attacks, as contas do escurecimento deixam de gastar tempo.

O que as pessoas gostam, e que não se deve estragar: trilha, mobilidade do Zero, Blade Armor, rotas alternativas, a dificuldade em si. O pedido recorrente é tirar a injustiça, não o desafio.

## Proposta

Uma reforma dentro do jogo original, no hub, com três predefinições em vez de duzentas chaves (cada item continua ajustável por dentro):

1. **Original**: nada muda. É o padrão (regra do projeto).
2. **Corrigido**: só tira a injustiça. Mesmo jogo, mesmas fases. A1 a A6, D2, F1, F2, F6 a F9, soltar o baixo (B2), vidas repostas a cada fase, falas (G2), carregamento (G4) e lentidão (G5).
3. **Reforma**: fases, Nightmare e chefes refeitos. Inclui o Corrigido.

O que ela teria e os outros projetos que levantamos não têm:

- **Nightmare com escolha.** O mapa mostra qual efeito está ativo, quem o causou e como limpá-lo. Cada efeito traz risco e prêmio (mais almas, item, rota que só existe com ele). Quem não quer, limpa. O efeito só entra depois que o jogador tem com que enfrentá-lo.
- **Toda fase com saída.** Regra de projeto: o X sem armadura e sem peças termina qualquer caminho obrigatório; armadura e peça abrem atalho e segredo. É também o critério de acediez: nem todo item precisa ser de todos, mas toda fase tem que poder ser terminada por todos os personagens (nº 587). Garantido por teste: roteiros de controle rodados no `psx-run`, sem janela, a cada mudança de fase. Nenhum projeto levantado menciona algo assim.
- **Resgate justo.** Reploid infectado vira subchefe pequeno: vencido, volta, com o item. Perder custa almas, não os 100%.
- **Magma Area refeita**: um ou dois anéis, não cinco, e a subida do magma visível. Manter os dois do caminho dividido é a sugestão do tópico (nº 812). **No hub:** feita assim, no modo Reforma: uma luta por partida, no caminho escolhido (docs/context/mmx6-motor.md, "Magma Area refeita").
- **Peças desde a primeira.** Um slot no rank D; armadura parcial utilizável.
- **As melhorias do hub** por cima: widescreen, 120 fps, salvamento automático, rebobinar, treino de chefes.

## Viabilidade (medido em 29/12/2026)

- Disco: Mega Man X6 (USA) (v1.1), SLUS-01395, 599.985.792 bytes, MD5 `237b6feddd1a88e86ab1cddc8822f03f`, SHA-256 `91ef53c12c3a3eb3362d51d524d3f83cd4ff8e68bf2d2ad6c5c8ea4e0310d318`, primeiro MiB `99e1b7d96176623e8b8280eb385a63d06934e7984828071e96e9024983ca443e`. É a imagem que o X6 Tweaks exige.
- O `backends/psx` da branch `feat/mmx5` abre o X6 **sem alteração**: vídeo de abertura inteiro (6000 quadros em 24 s, só no interpretador) e fase de introdução com três sequências de botões aleatórios, até perto do quadro 6000, sem travar. Parou no limite de 60 s que o teste tinha. Nada além da introdução foi testado.
- O `ROCK_X6.BIN` tem a mesma forma do `ROCK_X5.BIN`: 59 overlays (0x3B), tabela de setor e tamanho no começo. O recompilador com várias versões serve; falta achar os endereços de carga (os do X5 são `0x800EE970` e `0x800FA000`; no X6 parecem ser outros).
- 1429 das 2029 funções do executável do X6 (70%) têm igual no X5, ignorando endereços e constantes. Em volume de código são 38%, porque as iguais são as menores. O que se descobrir no X5 aproveita bastante aqui.
- O executável carrega em `0x80010000`, entrada `0x80054AD8`, compilado em 9/11/2001.
- **O cenário das fases já está decifrado.** Era o maior risco. O `ROCK_X6.DAT` tem 243 arquivos; os de fase são os de 0x5E a 0x7A, cada um um pacote: quantidade (32 bits), tamanho total, depois pares de tipo e tamanho, e o conteúdo a partir do byte 2048, alinhado em 2048.
  - tipo 0: as telas. Cada uma tem 16 por 16 blocos, 2 bytes por bloco (512 bytes). Os 14 bits de baixo são o número do bloco; os 2 de cima são um sinal que ainda não identificamos;
  - tipo 1: a definição dos blocos, 4 bytes cada. O primeiro byte separa chão, espinho, rampa e parede: parece ser a colisão;
  - prova: nos 29 arquivos, o maior número de bloco usado é exatamente o último da tabela, sem nenhum fora. A primeira metade das telas do arquivo 0x64, desenhada, mostra poços, rampas e espinhos; o resto são camadas de fundo.
- Depois do estudo descobrimos a grade de telas, qual arquivo é qual fase, os espaços por rank e o estado dos Reploids (mmx6-motor.md). Falta a tabela de inimigos, itens, portais e câmera.
- Depois do primeiro checkpoint o jogo carrega um segundo conjunto de blocos no vídeo; por isso o continue original não volta ao começo (acediez, nº 491). Uma fase refeita tem que respeitar essa divisão ou carregar os dois.
- Os desenhos de personagens e armas são comprimidos, e só existe descompressor público. É por isso que ninguém pôs armas especiais na Shadow Armor. No hub dá para contornar entregando o desenho já aberto.

### Endereços citados no tópico

Conferidos no executável: `0x8006D624` tabela de ranks; `0x8007523C` e `0x800752DC` dano do High Max (160 bytes, 2 por ataque: reação, com FF para rebater, e dano); `0x8006D5F7` opções padrão (0x18) e `0x8006D5F8` dificuldade padrão (1).

Só citados, a conferir em execução: `0x800CCED0` dados da partida (`+0x68` dificuldade, `+0x69` peças de armadura, `+0x70` peças disponíveis); `0x800970A0` dados do jogador na fase (`+5` ação, `+0x17` animação, `+0x26` flutuação, `+0x7C` botões, `+0x86` movimentos no ar, `+0x96` sabre, `+0xE7` personagem, `+0xF5` velocidade, `+0xF9` pulo); `0x8003B298` dash no ar; `0x8003F37C` duração do dash. O PDF passou por leitura de imagem, que troca 0, 8 e 3: não confiar em nenhum sem testar.

## Regras de uso do que é dos outros

- X6 Tweaks: sem licença formal. O FAQ do tópico oferece a documentação da página a quem quiser trabalhar no jogo; a outra pessoa, que queria adaptar o patch, acediez deu o aval pedindo só crédito (nº 983). Dá para estudar a documentação e reimplementar com crédito; para copiar código ou texto do patch, pedir.
- Remake / N's Edition: sem licença. Só medir e comparar; nada dele entra no projeto.
- MegaManX6Recomp: PolyForm Noncommercial. Só leitura.
- Retradução de DuoDynamo e arte de MetalWario64: só com permissão de cada autoria.
- Fase refeita é guardada como instrução de montagem (qual bloco vai onde), sem blocos nem arte do jogo no repositório.

## Ordem sugerida

1. ~~Ler a planilha de pesquisa do X6 Tweaks.~~ Feito.
2. ~~Módulo `mmx6` mínimo no hub.~~ Feito.
3. ~~Mapa da memória do que o modo Corrigido usa.~~ Feito.
4. ~~Modo Corrigido.~~ Feito: quatorze correções. Sem confirmação ficaram o Zero depois dos oito Investigadores (A6) e o pé do Zero (F9).
5. Tabela de inimigos, itens e câmera, e um teste que remonte uma fase igual à original. Não foi preciso: cada mudança é uma tabela pequena por cima do original.
6. ~~Prova da reforma em uma fase só, a Magma Area.~~ Feita.
7. ~~As outras fases, Nightmare com escolha, resgate justo, chefes, Gate's Lab.~~ Feito em 30/12/2026, a pedido do usuário, antes de ele jogar a Magma Area.
8. O usuário jogar tudo e dizer o que ficou fácil, difícil ou estranho.

## Fontes

- Mecânica: [Nightmare Phenomenon](https://megaman.miraheze.org/wiki/Nightmare_Phenomenon), [Injured Reploids](https://megaman.miraheze.org/wiki/Injured_Reploids), [Secret Lab](https://megaman.miraheze.org/wiki/Secret_Lab) e [Zero Nightmare](https://megaman.miraheze.org/wiki/Zero_Nightmare) (MMKB); [guia do Nightmare](https://steamcommunity.com/sharedfiles/filedetails/?id=1449622201) e [guia dos resgates](https://steamcommunity.com/sharedfiles/filedetails/?id=3389542731) (Steam); [MMHP](http://www.mmhp.net/GameHints/MMX6.html).
- Críticas: [Musing 39](https://mmhp.net/Commentaries/Musing39.html), [discussão no Steam](https://steamcommunity.com/app/743900/discussions/0/1743342466032115479), [Wikipedia](https://en.wikipedia.org/wiki/Mega_Man_X6), [ResetEra](https://www.resetera.com/threads/someone-is-remaking-mega-man-x6-and-it-looks-good.1436803/).
- Projetos: [X6 Tweaks, cópia do leia-me da 2.4](https://www.retrostic.com/romhacks/mega-man-x6-tweaks), [MegaManX6Recomp](https://github.com/mstan/MegaManX6Recomp), [X5 Tweaks](https://cdromance.com/improvements/mega-man-x5-tweaks), [Viral Nightmare](https://www.rockman-corner.com/2026/02/mega-man-x-viral-nightmare-x6-fan.html).
- Discussão do X6 Tweaks no Romhacking.net: PDF do usuário, fora do repositório. Remake: [página no Archive.org](https://archive.org/details/mega-man-x-6-remake-x-playthrough-720p-60fps-h-264-128kbit-aac). N's Edition: [CDRomance](https://cdromance.org/psx-iso/mega-man-x6-ns-edition-hack/).
- Planilha de pesquisa de acediez (endereços, arquivos, código comentado): [Romhacking.net, documento 780](http://www.romhacking.net/documents/780/). Cópia do usuário, fora do repositório. Lidas as abas das correções feitas, não as 60.
