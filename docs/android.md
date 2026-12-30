# Build no Android

O app Android é o mesmo hub do desktop (core/, backends/ e games/), compilado como biblioteca nativa (`libmain.so`) dentro de um projeto Gradle em platform/android. O SDL2 é compilado da fonte (licença zlib) pelo mesmo CMakeLists.txt da raiz.

**O APK leva o código gerado das ROMs** (games/mmx1/gen a games/mmx6/gen, quando existem). Ele serve para uso pessoal, no aparelho de quem tem a ROM, e não pode ser distribuído. Sem o gen de um jogo, ele roda só no interpretador.

**APK público (Releases):** compile num clone limpo do repositório, sem nenhuma pasta games/*/gen (o log do CMake tem que dizer "sem código gerado" nos seis jogos), e suba `versionCode` e `versionName` em platform/android/app/build.gradle.

## Pré-requisitos

- Android SDK com `platforms;android-36`, `build-tools;36.x`, `ndk;28.2.13676358` e `cmake;3.31.6` (o caminho vem do `ANDROID_HOME`, ou de `sdk.dir` em platform/android/local.properties, que fica fora do git).
- JDK 17. O Gradle 8.7 não roda com o JDK 25: aponte o `JAVA_HOME` para o 17 só no comando do build.
- Gradle 8.7 (o projeto não traz o wrapper). O plugin do Android (AGP 8.5.2) é baixado no primeiro build.
- Fonte do SDL2 2.32.10 extraída em deps/src/SDL2-2.32.10 (o zip "SDL2-2.32.10.zip" do release no GitHub). Outro lugar: `-Pmmx.sdl2Dir=...` no Gradle. Num worktree, que não tem a pasta deps, aponte para a da pasta principal: sem isso o Java falha com "package org.libsdl.app does not exist".

## Compilar

No Git Bash, a partir de platform/android:

```
export JAVA_HOME="/c/Program Files/Eclipse Adoptium/jdk-17.0.21.10002-hotspot"
/c/Android/gradle-8.7/bin/gradle assembleRelease
```

O APK sai em platform/android/app/build/outputs/apk/release/app-release.apk. O release é otimizado e assinado com a chave de debug do SDK, para instalar direto. O `assembleDebug` compila o C sem otimização: a emulação leva mais que o dobro do tempo.

ABIs: arm64-v8a (celulares) e x86_64 (emulador). O `minSdk` é 26 (Android 8).

Instalar e abrir:

```
adb install -r app/build/outputs/apk/release/app-release.apk
adb shell am start -n org.maverickhub.app/.HubActivity
```

O identificador do app é `org.maverickhub.app`. Até a v0.1 do Android ele era `org.mmxhub.app`; o app antigo, se instalado, é outro app e pode ser desinstalado.

## Como funciona

- **Tela**: sempre deitada e em tela cheia. GLES 3.0; os shaders usam `precision highp`.
- **Escolha da ROM**: tocar no X1 sem ROM abre o seletor de arquivos do sistema (`HubActivity.pickFile`, chamado do C por JNI em `host_request_file`). O arquivo é copiado para a pasta interna do app como `escolhido.tmp` e entregue ao hub como um arquivo arrastado. Se o SHA-256 confere, a cópia passa a se chamar `rom-mmx1.bin` (`host_adopt_file`) e o caminho fica nas opções. Um arquivo errado não apaga a ROM boa escolhida antes, e a cópia recusada é apagada. Um arquivo de outro jogo do hub vai para o jogo dele.
- **Discos do X4, do X5 e do X6**: escolha o `.bin` (o `.cue` é recusado com um aviso, porque sozinho ele não tem o jogo). A cópia tem mais de 500 MB e fica em `rom-mmx4.bin`, `rom-mmx5.bin` ou `rom-mmx6.bin`; durante a cópia e a conferência, o hub mostra "Carregando o disco" e pede para aguardar (`nativeFetching` no Java, `host_fetching` no C). É preciso ter esse espaço livre no aparelho.
- **Mod do X5 (Tweaks)**: em Instalar mod, escolha o `.xdelta` (extraído do `.7z`) ou um `.zip` com ele. Na primeira vez que o jogo abre com o mod, o disco modificado é montado e ocupa mais 145 MB (docs/context/mods.md).
- **Pasta de dados**: a pasta externa do app, `Android/data/org.maverickhub.app/files/` (abre pelo USB). Lá ficam o maverick-hub.cfg, as capturas e o MSU-1 (`msu1/mmx1/`). Arquivo posto ali com `adb push` fica do usuário `shell` com permissão 644, e o app (do grupo `ext_data_rw`) não consegue gravar por cima: depois do push, `adb shell chmod 660 <arquivo>`. Foi o que fez o save state falhar ("Não deu pra salvar o estado") em 21/12/2026, com o `mmx1-estado.sav` trocado por adb.
- **Opções**: gravadas a cada mudança, porque o sistema costuma encerrar o app sem passar pelo fim do main.
- **Fundo**: ao sair do app, o menu do jogo abre (o jogo já fica parado enquanto o app está no fundo).
- **Log**: stdout e stderr vão para o logcat com a marca `maverick-hub` (`adb logcat -s maverick-hub`).
- **Fibers**: backend em assembly próprio para AArch64 e x86_64 em core/fiber (o bionic não tem ucontext).

## Controles de toque (core/input/touch)

- Direcional à esquerda (8 direções; o dedo que começa nele continua nele até soltar).
- A, B, X e Y à direita, na posição do controle do SNES. Um toque entre dois botões aperta os dois.
- L e R nos cantos de cima, Select e Start embaixo no meio, MENU em cima no meio.
- Do X4 ao X6, os quatro botões trazem os símbolos do PlayStation (✕ ○ □ △) e aparecem também L2 e R2.
- Na tela inicial não há controle: toque num jogo para escolher e toque de novo para jogar.
- No menu: toque num item para escolher e de novo para mudar o valor ou confirmar. O direcional e A/B também navegam.
- Opção `input.touch`: `auto` (padrão: aparece no Android, some quando um controle ou teclado é usado e volta no próximo toque), `on` ou `off`. O `off` vale só durante o jogo: no hub e nos menus, o toque continua como em `auto`. No menu: Controle > Controle na tela.
- O botão "voltar" do Android abre o menu.

## Testes sem aparelho

Num emulador do SDK (imagem `system-images;android-34;google_apis;x86_64`, aceleração WHPX):

```
emulator -avd <nome> -no-window -no-audio -gpu swiftshader_indirect
```

A atividade aceita argumentos de linha de comando num extra do intent, para testes:

```
adb shell am start -n org.maverickhub.app/.HubActivity --es args "'--recomp on --fibers on --perf /data/user/0/org.maverickhub.app/files/rom-mmx1.bin'"
```

`--perf` escreve no log, a cada 600 quadros, o tempo médio da emulação e do quadro inteiro.

## Resultados (15/12/2026, emulador x86_64)

- Hub, seletor de arquivos, conferência da ROM, opções gravadas e retomada do app funcionando.
- Jogo com `--recomp on --fibers on`: as 345 rotinas em uso, backend de fiber asm-x86_64, sem erro até a fase de introdução.
- Release: emulação em cerca de 7,6 ms por quadro. No desktop (MSVC, mesma máquina) são cerca de 9,5 ms. O quadro inteiro no emulador fica em cerca de 18 ms porque o GL do emulador é por software (SwiftShader a 2400x1080); num aparelho de verdade, a GPU desenha.
- Widescreen e menu por toque conferidos na tela do emulador (2400x1080).
- Não testado: arm64 num aparelho de verdade (compila, e o backend de fiber AArch64 foi conferido só na desmontagem), som, controle Bluetooth, 120 fps numa tela de 120 Hz.

## Resultados (15/12/2026, AYN Odin 2 Portal)

- Aparelho: Android 13, arm64-v8a, Adreno 740, tela de 1920x1080 a 120 Hz. O host detecta "tela a 120 Hz, vsync ligado, ritmo por relógio".
- APK release instalado como Maverick Hub (`org.maverickhub.app`). O hub novo aparece na tela inteira (4 px por unidade) e a navegação pela grade responde ao direcional.
- Ainda não testado: o jogo em si (a ROM precisa ser escolhida no aparelho), fibers AArch64 rodando, som e 120 fps.

### Segunda rodada (15/12/2026)

- O jogo rodou no Odin com as 417 rotinas e o backend de fiber asm-arm64 (`task_fibers: ligado (backend asm-arm64...)`). Emulação em 5 a 6 ms por quadro.
- Ritmo: numa tela de 120 Hz com vsync, o host esperava pelo relógio por cima do vsync e o quadro médio ficava em 17,6 ms (56,8 quadros/s); com o 120 fps, 18 a 22 ms (44,8 quadros/s, 89,6 imagens/s). Agora, numa tela múltipla de 60 Hz, cada quadro vai k vezes e a troca de buffers dá o ritmo (`host_vsync_multiple`): 16,9 ms com ou sem 120 fps e widescreen (a tela entrega cerca de 118,6 trocas por segundo; o controle de taxa do som vai até 2% para acompanhar).
- 120 fps: o painel de desempenho mostra 59,3 quadros do jogo e cerca de 119 imagens por segundo. O quadro anterior é mostrado logo depois de emular o seguinte e o do meio vem depois (meio quadro de atraso), para não juntar emulação e quadro do meio no mesmo intervalo.
- Botão Voltar: no Odin ele vem do controle embutido como KEYCODE_BACK e o SDL o tratava como o SELECT do controle (Select do SNES). A HubActivity o intercepta (`dispatchKeyEvent`) e manda como a tecla Voltar do sistema, que abre e fecha o menu. Testado com `adb shell input gamepad keyevent KEYCODE_BACK`.
- Widescreen ligado pelo menu no meio do jogo funciona no Odin (testado com `--option-at` e com o menu por adb). Com a proporção "Esticar" a largura extra era 0 e ligar o widescreen não mudava nada; agora vale a conta do pixel quadrado.

## Resultados do X2 (24/12/2026, emulador x86_64)

- APK release com o X1 e o X2 (7,2 MB). O hub mostra os dois cartões; o X2 pede a própria ROM na primeira vez (`rom-mmx2.bin` na pasta de dados).
- O X2 roda com `--game mmx2 --recomp on --fibers on`: 453 rotinas, backend asm-x86_64, Cx4, sem erro da seleção de fases até o começo do Bubble Crab. Com widescreen, 120 fps, brilho, luz, profundidade e sombra ligados, os shaders compilaram no OpenGL ES 3.0 (o cenário com eles ligados não foi olhado no emulador, que desenha por software e roda devagar).
- Emulação em 9 a 13 ms por quadro no emulador, com o código recompilado e sem melhorias.
- Instalado no Odin em 24/12/2026, 14:39; ainda não aberto lá.

## Resultados do X3 (24/12/2026, emulador x86_64)

- APK release com os três jogos (9,1 MB). O X3 usa `rom-mmx3.bin` na pasta de dados.
- `--game mmx3 --recomp on --fibers on`: 530 rotinas (42 cedem a vez), começo da fase do Blast Hornet com widescreen, brilho, luz, profundidade, sombra e emblemas dos itens. Emulação em 13,6 ms por quadro. X1 e X2 abertos com o mesmo APK.
- Ao fechar (Voltar no hub ou "Sair do jogo"), o processo do app acaba junto com a atividade (`HubActivity.onDestroy`, 24/12/2026). Sem isso o Android guardava o processo, e a abertura seguinte rodava o main nativo com as variáveis da vez anterior: o app fechava na hora.
- Logo depois de o emulador ligar, a tela inicial do Android pode passar na frente do app aberto por `am start`: espere uns 20 s.
- Não instalado no Odin.

## Resultados do X4 (29/12/2026, emulador x86_64, Android 14)

- APK release com os quatro jogos: 31,7 MB (o código gerado do X4 é o mais comprido), de 29/12, 19:18, SHA-256 `b0c00b97…d43d9f50`. Nenhum bloco das ROMs nem do disco dentro dele, por amostragem.
- Disco escolhido pelo seletor do sistema, copiado e conferido. O `.cue`, um arquivo de 20 MB que não é o jogo e o disco entregue com o X1 escolhido tiveram o tratamento certo.
- O X4 abre com o código recompilado. Andar, pular, carregar o tiro e abrir o menu por toque funcionam. Uma tradução PPF de teste, instalada pelo seletor, entrou no jogo.
- Emulação em 3,3 a 4,3 ms por quadro no original e 8 ms com todas as melhorias ligadas (1,1 ms é do rebobinar). O X1, no mesmo APK e no mesmo emulador, leva 7,6 a 8,5 ms.
- Não testado: aparelho arm64 de verdade, som, controle, 120 fps numa tela de 120 Hz (o arm64 veio depois, abaixo).
- **Versão do app**: os APKs de 29/12 com o X4 têm o versionCode 1. A v0.9.0 pública é a 2, e o Android recusa pôr um número menor por cima (`INSTALL_FAILED_VERSION_DOWNGRADE`). Desde a junção com a `main`, a `feat/mmx4` está no 3 (0.10.0). Não desinstale para contornar uma recusa, porque isso apaga os salvamentos.

### No Odin 2 Portal (29/12/2026)

- APK das 20:12 (SHA-256 `12258fe5…2a61de`) instalado por cima da versão 0.1 de 24/12; os dados do app ficaram iguais.
- X4 rodado sem janela e sem som (`--headless`, pelos argumentos do `am start`) até o quadro 5300: estado da máquina e imagem iguais byte a byte aos do PC, no original e com as melhorias.
- Emulação, em ms por quadro (média de 600 quadros, o maior dos dois blocos), nos trechos que mais pesaram no PC entre os 24:

  | Trecho | Interpretador, original | Interpretador, tudo ligado | Código gerado, tudo ligado |
  |---|---|---|---|
  | Air Force, 2º trecho | 3,0 | 5,5 | 3,7 |
  | Military Train, 2º trecho | 3,0 | 5,4 | não medido |
  | Cyber Space, 1º trecho | 3,1 | 5,7 | não medido |
  | Final Weapon 1, 2º trecho | 3,2 | 5,9 | 4,0 |

  O interpretador (`--recomp off`) é o que roda no APK público, sem o código gerado. "Tudo ligado" inclui o quadro do meio dos 120 fps; some 0,3 ms do rebobinar e cerca de 0,4 ms do mapa do brilho, que sem janela não é feito (medido no PC). Não inclui o desenho na tela.
- Pior quadro: no PC, até 1,8 vez a média do mesmo trecho. No Odin não foi medido; pela mesma proporção, seriam uns 11 ms no interpretador com tudo ligado.
- Rodada longa: 7.600 quadros seguidos no interpretador, sem perder velocidade nem esquentar a bateria.
- Para medir de novo com o quadro do meio sem janela, passe também `--interp-shot`: só `video.interpolation = on` não o liga nesse modo.
- Falta ver a imagem, o som, o controle e os 120 fps.

## X1, X2 e X3 com a emulação nova (30/12/2026, Odin 2 Portal)

APK 0.10.0 (versionCode 3, SHA-256 `51fb2d6b…6d32`), com o desenho por linha e o relógio aos saltos, instalado por cima do de 29/12, 20:12. Os 53 arquivos de dados ficaram iguais e o hub abriu com os quatro jogos.

Emulação em ms por quadro, no interpretador, sem janela e sem som (média de 600 quadros, o maior dos dois blocos, duas rodadas com diferença de até 0,1 ms):

| Jogo | Original, antes | Original, agora | Tudo ligado, antes | Tudo ligado, agora |
|---|---|---|---|---|
| X1 (Flame Mammoth) | 4,3 | 1,8 | 6,0 | 2,2 |
| X2 (Bubble Crab) | 5,9 | 2,0 | 8,5 | 2,6 |
| X3 (Blast Hornet) | 3,9 | 1,6 | 5,5 | 2,0 |

- "Tudo ligado" é widescreen, sprites sem limite, brilho, luz e os outros efeitos. O quadro do meio dos 120 fps não entra: nos jogos de SNES, sem janela, ele só é desenhado no `--interp-shot`.
- As telas, os quadros do meio e os estados gerados no aparelho (21 arquivos) saíram iguais aos do APK anterior e aos do PC.
- O app não começa a rodar com a tela do aparelho apagada: antes do `am start`, use `adb shell input keyevent KEYCODE_WAKEUP`.

## Resultados do X5 (30/12/2026, emulador x86_64, Android 14)

- APK release com os cinco jogos, de 30/12, 09:53, SHA-256 `eb3879b2…cb52261b`: 86 MB, porque leva o código gerado do X5 com o do mod Tweaks, em duas ABIs.
- O disco e o `.xdelta` do Tweaks foram escolhidos pelo seletor do sistema. A cópia e a conferência do disco levaram uns 12 segundos. O disco modificado foi montado ao abrir o jogo pela primeira vez, em cerca de 10 segundos, com uma barra de progresso.
- Com o mod e o Remaster ligados: aviso do Tweaks (1.0 RC3), fase do Mattrex em widescreen com o brilho e a lava, controles de toque com os símbolos do PlayStation. Treino do Grizzly Slash aberto pelo menu: a luta começa e o chefe ataca.
- Estados salvos no PC abrem no Android. Três fases com o Tweaks, 1.210 quadros cada, no original e com tudo ligado: as 12 imagens (o quadro e o quadro do meio) são iguais byte a byte às do PC.
- Emulação sem janela, com o código gerado, em ms por quadro (média de 600 quadros, o maior dos dois blocos):

  | Fase | Original | Tudo ligado |
  |---|---|---|
  | Mattrex, 2º trecho | 6,0 | 8,3 |
  | Zero Space 4 | 4,6 | 7,0 |
  | Dark Dizzy, 1º trecho | 6,1 | 9,1 |

  O emulador divide a máquina com outros programas, e o primeiro bloco inclui a abertura. Não é a velocidade de um aparelho.

### No Odin 2 Portal (30/12/2026)

- APK das 10:49, da `feat/mmx5` já com a emulação nova do SNES (SHA-256 `2152d6f7…e121f4`), instalado às 10:50 por cima do 0.10.0 anterior. Os 53 arquivos de dados ficaram iguais, e o hub abriu com os cinco jogos e as opções de antes. O disco do X5 e o `.xdelta` do Tweaks estão na pasta Download.
- X5 com o Tweaks, sem janela e sem som: as 12 imagens das três fases são iguais byte a byte às do PC.
- Emulação em ms por quadro (média de 600 quadros, o maior dos dois blocos):

  | Fase | Código gerado, original | Código gerado, tudo ligado | Interpretador, tudo ligado |
  |---|---|---|---|
  | Mattrex, 2º trecho | 2,1 | 3,5 | 5,9 |
  | Zero Space 4 | 1,8 | 3,0 | 5,4 |
  | Dark Dizzy, 1º trecho | 2,4 | 4,1 | 6,7 |

  Não inclui o desenho na tela.
- Numa pasta de teste, não use `chmod -R 770`: tira o setgid, e o `adb` deixa de ler o que o app grava. Use `chmod 2770`.
- Falta ver a imagem na tela, o som, o controle e os 120 fps.

## Resultados do X6 (30/12/2026, emulador x86_64, Android 14)

- APK release com os seis jogos e os 120 fps em meios pixels, de 30/12, 12:48, SHA-256 `e8c531f0…4bca58`: 122 MB, em duas ABIs.
- Estados salvos no PC abrem no Android. Três fases (North Pole Area, Central Museum e Inami Temple), 1.210 quadros cada, no original e com tudo ligado: as 18 imagens (dois quadros e um quadro do meio de cada) são iguais byte a byte às do PC.
- Emulação sem janela, com o código gerado, em ms por quadro (média de 600 quadros, o maior dos dois blocos):

  | Fase | Original | Tudo ligado |
  |---|---|---|
  | North Pole Area | 6,4 | 7,0 |
  | Central Museum | 4,5 | 5,3 |
  | Inami Temple | 5,6 | 7,4 |

  Não é a velocidade de um aparelho. Entre uma medição e outra o número variou até 40%, conforme a carga da máquina.
- Vistos na tela, num APK de uma hora antes, sem os meios pixels: disco escolhido pelo seletor do sistema (cópia e conferência em uns 10 segundos), abertura, começo da Blizzard Wolfang em widescreen, controles de toque com os símbolos do PlayStation, roda de armas pelo botão de toque e menu de opções em inglês, o idioma do sistema.

### No Odin 2 Portal (30/12/2026)

- O mesmo APK, instalado às 12:50 por cima do das 12:31, com o aval do usuário. Os 53 arquivos de dados continuam lá, com os mesmos tamanhos e datas. O hub abre com os seis jogos e acrescentou às opções só as linhas do Remaster do X6.
- O disco do X6 está na pasta Download, com o SHA-256 conferido, e o usuário já o escolheu no hub.
- Dois defeitos vistos pelo usuário: o aviso da cópia ficava parado em 0% (o Android não troca o texto de um Toast que já está na tela), e o toque não funcionava no hub, porque lá `input.touch` está em `off` e isso desligava o toque também no hub e nos menus. Corrigidos e conferidos no emulador. O APK novo (SHA-256 `159a382c…a366`) foi instalado às 13:13, com o aval do usuário, e os 53 arquivos de dados continuam iguais; falta abri-lo lá.
- O APK com o modo Reforma (SHA-256 `ff91a073…f37704`) foi instalado às 16:42, com o aval do usuário, e os 53 arquivos de dados continuam iguais. Falta abri-lo lá.
- Falta o que depende de jogar: velocidade, som, controle e 120 fps do X6.

### Modo Reforma (30/12/2026, emulador)

- Amazon Area, North Pole Area, Magma Area, Central Museum, Inami Temple e Secret Lab 2, da carga da fase até 1.300 quadros, com o X andando e atirando: as 18 imagens são iguais byte a byte às do PC.
- "O que muda: antes e agora" abre, avança, volta e fecha pelo toque.

O ícone do app sai de `tools/art/app_icon.py` (desenho próprio com a fonte pesada do core), que grava os `res/mipmap-*/ic_launcher.png`.

### 120 fps em meios pixels (30/12/2026)

- APK das 12:31, dos seis jogos (SHA-256 `d54cbdee…0ac5fb71`, 132,5 MB com o código gerado do X1 ao X6, em duas ABIs), instalado por cima do das 10:50 com o aval do usuário. Os 53 arquivos de dados ficaram iguais.
- X1 a X4 em janela, com as opções dele e o som mudo: 118,7 imagens por segundo, nenhuma perdida. As medidas estão em docs/context/mmx1-120fps.md, "Meio pixel".
