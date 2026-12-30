/* Idiomas: ver i18n.h. Sem ¿ e ¡ nos textos: as fontes não têm. */
#include "ui/i18n.h"

#include <stdint.h>
#include <string.h>

#include <SDL.h>

typedef struct TrEntry {
  const char *pt, *en, *es;
} TrEntry;

static const TrEntry k_tr[] = {
    /* rodapés */
    {"SETAS: escolher e mudar   ENTER: confirmar   ESC: voltar", "ARROWS: select and change   ENTER: confirm   ESC: back",
     "FLECHAS: elegir y cambiar   ENTER: confirmar   ESC: volver"},
    {"DIRECIONAL: escolher e mudar   A: confirmar   B: voltar", "D-PAD: select and change   A: confirm   B: back",
     "CRUCETA: elegir y cambiar   A: confirmar   B: volver"},
    {"TOQUE: escolher   DE NOVO: mudar   MENU: voltar", "TAP: select   AGAIN: change   MENU: back",
     "TOCA: elegir   OTRA VEZ: cambiar   MENÚ: volver"},
    {"TOQUE: escolher   DE NOVO: jogar   ENGRENAGEM: opções   VOLTAR: sair",
     "TAP: select   AGAIN: play   GEAR: options   BACK: quit",
     "TOCA: elegir   OTRA VEZ: jugar   ENGRANAJE: opciones   ATRÁS: salir"},
    {"DIRECIONAL: escolher   A: jogar   X: modo   Y: opções   B: sair",
     "D-PAD: select   A: play   X: mode   Y: options   B: quit",
     "CRUCETA: elegir   A: jugar   X: modo   Y: opciones   B: salir"},
    {"SETAS: escolher   ENTER: jogar   M: modo   TAB: opções   ESC: sair",
     "ARROWS: select   ENTER: play   M: mode   TAB: options   ESC: quit",
     "FLECHAS: elegir   ENTER: jugar   M: modo   TAB: opciones   ESC: salir"},

    /* modo Original / Remaster */
    {"Modo", "Mode", "Modo"},
    {"Personalizado", "Custom", "Personalizado"},
    {"Remaster liga as melhorias recomendadas em todos os jogos.", "Remaster turns on the recommended enhancements in every game.",
     "Remaster activa las mejoras recomendadas en todos los juegos."},
    {"COMO NO CONSOLE", "AS ON THE CONSOLE", "COMO EN LA CONSOLA"},
    {"MELHORIAS LIGADAS", "ENHANCEMENTS ON", "MEJORAS ACTIVADAS"},
    {"PERSONALIZADO", "CUSTOM", "PERSONALIZADO"},
    {"Original: todos os jogos como no console.", "Original: every game as on the console.",
     "Original: todos los juegos como en la consola."},
    {"Remaster: widescreen, 120 fps, efeitos visuais, roda de armas e salvamento automático em todos os jogos.",
     "Remaster: widescreen, 120 fps, visual effects, weapon wheel and autosave in every game.",
     "Remaster: widescreen, 120 fps, efectos visuales, rueda de armas y guardado automático en todos los juegos."},
    {"Personalizado: as melhorias que você escolheu.", "Custom: the enhancements you picked.",
     "Personalizado: las mejoras que elegiste."},

    /* roda de armas */
    {"Roda de armas", "Weapon wheel", "Rueda de armas"},
    {"Analógico direito: troca de arma e usa sub-tanque sem pausar.", "Right stick: switch weapons and use a sub-tank without pausing.",
     "Stick derecho: cambia de arma y usa un subtanque sin pausar."},
    {"Sub-tanque", "Sub-tank", "Subtanque"},

    /* jogos de PlayStation */
    {"Carregamento rápido", "Fast loading", "Carga rápida"},
    {"As telas de \"Now Loading\" passam bem mais depressa.", "The \"Now Loading\" screens go by much faster.",
     "Las pantallas de \"Now Loading\" pasan mucho más rápido."},
    {"Os tiros do X e o sabre do Zero brilham com a própria cor e deixam rastro.",
     "X's shots and Zero's saber glow in their own color and leave a trail.",
     "Los disparos de X y el sable de Zero brillan con su color y dejan estela."},
    {"Sombra do personagem", "Character shadow", "Sombra del personaje"},
    {"Tiros e explosões por perto projetam a sombra do X ou do Zero no cenário.",
     "Nearby shots and explosions cast X's or Zero's shadow on the scenery.",
     "Disparos y explosiones proyectan la sombra de X o Zero en el escenario."},
    {"Carregar o jogo do X", "Load X's game", "Cargar la partida de X"},
    {"Carregar o jogo do Zero", "Load Zero's game", "Cargar la partida de Zero"},
    {"%d de 8 chefes, %d corações, %d sub-tanques, faltam %d horas.",
     "%d of 8 bosses, %d hearts, %d sub-tanks, %d hours left.",
     "%d de 8 jefes, %d corazones, %d subtanques, quedan %d horas."},
    {"%d de 8 chefes, %d corações, %d sub-tanques.", "%d of 8 bosses, %d hearts, %d sub-tanks.",
     "%d de 8 jefes, %d corazones, %d subtanques."},
    {"Carregando o jogo salvo...", "Loading the saved game...", "Cargando la partida guardada..."},
    {"Tanque de armas", "Weapon tank", "Tanque de armas"},
    {"Personagem", "Character", "Personaje"},
    {"Corações", "Hearts", "Corazones"},
    {"Só o Zero", "Zero only", "Solo Zero"},
    {"Quadrado", "Square", "Cuadrado"},
    {"Círculo", "Circle", "Círculo"},
    {"Triângulo", "Triangle", "Triángulo"},
    {"Tradução ou mod", "Translation or mod", "Traducción o mod"},
    {"Tradução ou mod no disco. Vale ao abrir o jogo.", "Translation or mod on the disc. Applies when the game starts.",
     "Traducción o mod en el disco. Se aplica al abrir el juego."},
    {"Preparando o mod. Só na primeira vez...", "Preparing the mod. Only the first time...",
     "Preparando el mod. Solo la primera vez..."},
    {"Arraste a pasta do mod, o .ppf ou o .xdelta para a janela.",
     "Drag the mod folder, the .ppf or the .xdelta into the window.",
     "Arrastra la carpeta del mod, el .ppf o el .xdelta a la ventana."},
    {"Escolha um .zip, um .ppf ou um .xdelta.", "Choose a .zip, a .ppf or an .xdelta.",
     "Elige un .zip, un .ppf o un .xdelta."},
    {"Escolha a pasta com o patch (.ppf ou .xdelta).", "Choose the folder with the patch (.ppf or .xdelta).",
     "Elige la carpeta con el parche (.ppf o .xdelta)."},
    {"Cada pasta ali dentro é um mod; .ppf e .xdelta soltos também.",
     "Each folder in there is a mod; loose .ppf and .xdelta files too.",
     "Cada carpeta ahí dentro es un mod; los .ppf y .xdelta sueltos también."},
    {"Nenhum patch (.ppf ou .xdelta) ali.", "No patch (.ppf or .xdelta) in there.",
     "No hay ningún parche (.ppf o .xdelta) ahí."},

    /* X6 */
    {"Modo de jogo", "Game mode", "Modo de juego"},
    {"Corrigido", "Fixed", "Corregido"},
    {"Reforma", "Reform", "Reforma"},
    {"No modo Reforma", "In Reform mode", "En el modo Reforma"},
    {"Nos modos Corrigido e Reforma", "In Fixed and Reform modes", "En los modos Corregido y Reforma"},
    {"Corrigido: as mesmas fases, sem as injustiças. Reforma: também com fases refeitas.",
     "Fixed: the same stages without the unfair parts. Reform: rebuilt stages too.",
     "Corregido: las mismas fases, sin las injusticias. Reforma: también fases rehechas."},
    {"Magma Area refeita", "Rebuilt Magma Area", "Magma Area rehecha"},
    {"Uma luta com o anel em vez de cinco, e o magma sobe à vista. Vale ao entrar na fase.",
     "One ring fight instead of five, and the magma rises in plain sight. Applies on entering the stage.",
     "Un combate con el anillo en vez de cinco, y el magma sube a la vista. Vale al entrar en la fase."},
    {"Reploids voltam", "Reploids come back", "Los Reploids vuelven"},
    {"Quem morreu ou foi infectado está lá de novo quando a fase recomeça.",
     "Anyone killed or infected is there again when the stage restarts.",
     "Quien murió o fue infectado está ahí de nuevo cuando la fase recomienza."},
    {"Sair de qualquer fase", "Leave any stage", "Salir de cualquier fase"},
    {"\"Exit Stage\" na pausa mesmo sem ter vencido a fase.", "\"Exit Stage\" in the pause menu even if the stage isn't cleared.",
     "\"Exit Stage\" en la pausa aunque no hayas superado la fase."},
    {"Vidas a cada fase", "Lives for each stage", "Vidas en cada fase"},
    {"Toda fase começa com pelo menos 2 vidas, ou 4 com o EX Tank.", "Every stage starts with at least 2 lives, or 4 with the EX Tank.",
     "Cada fase empieza con al menos 2 vidas, o 4 con el EX Tank."},
    {"Uma peça desde o rank D", "One part from rank D", "Una pieza desde el rango D"},
    {"No original, as peças resgatadas só servem do rank A em diante.", "In the original, rescued parts are only usable from rank A up.",
     "En el original, las piezas rescatadas solo sirven desde el rango A."},
    {"Passagem nos laboratórios", "Path through the labs", "Paso en los laboratorios"},
    {"Laboratórios do Gate: dá para passar com o X sem peça nem armadura.", "Gate's labs: X can get through with no parts and no armor.",
     "Laboratorios de Gate: X puede pasar sin piezas ni armadura."},
    {"Agachado sob a prensa", "Crouch under the press", "Agachado bajo la prensa"},
    {"Soltar o baixo não levanta o personagem enquanto ele não couber em pé.",
     "Releasing down doesn't make the character stand up while there is no room.",
     "Soltar abajo no levanta al personaje mientras no quepa de pie."},
    {"Sentsuizan cancelável", "Cancelable Sentsuizan", "Sentsuizan cancelable"},
    {"Zero: soltar o ataque interrompe o mergulho, que no original vai até o fim.",
     "Zero: releasing attack stops the dive, which in the original can't be stopped.",
     "Zero: soltar el ataque corta la caída, que en el original llega hasta el final."},
    {"Guard Shell sem dano repetido", "No repeated Guard Shell damage", "Guard Shell sin daño repetido"},
    {"Tira um erro que ajuda: com o escudo encostado, o sabre acerta a cada quadro.",
     "Removes a helpful bug: with the shield touching, the saber hits every frame.",
     "Quita un error que ayuda: con el escudo pegado, el sable golpea en cada cuadro."},
    {"Blade: carregado mais forte", "Blade: stronger charged attacks", "Blade: cargado más fuerte"},
    {"No original, o tiro e o sabre carregados tiram menos que os outros.",
     "In the original, the charged shot and saber do less damage than the others.",
     "En el original, el disparo y el sable cargados quitan menos que los otros."},
    {"Falcon: tiro e dash do X5", "Falcon: X5's shot and dash", "Falcon: disparo y dash del X5"},
    {"O tiro carregado atravessa, e cima ou baixo leva o dash na diagonal.",
     "The charged shot pierces, and up or down makes the dash diagonal.",
     "El disparo cargado atraviesa, y arriba o abajo hace el dash en diagonal."},
    {"Erros pequenos", "Small bugs", "Errores pequeños"},
    {"Rekkoha e figuras das peças no relatório; nível do High Max e do Illumina.",
     "Rekkoha and part icons in the report; High Max's and Illumina's level.",
     "Rekkoha e iconos de las piezas en el informe; nivel de High Max e Illumina."},
    {"Falas cortadas", "Cut voice lines", "Voces cortadas"},
    {"O nome de cada chefe e a queixa de vida baixa: estão no disco, sem uso.",
     "Each boss's name and the low-health line: they are on the disc, unused.",
     "El nombre de cada jefe y la queja de vida baja: están en el disco, sin uso."},
    {"Fala do título", "Title voice", "Voz del título"},
    {"A voz japonesa na tela de título, que diz \"Rockman X6\".", "The Japanese voice on the title screen, which says \"Rockman X6\".",
     "La voz japonesa en la pantalla de título, que dice \"Rockman X6\"."},
    {"Giga Attack sem lentidão", "No Giga Attack slowdown", "Giga Attack sin lentitud"},
    {"No original o jogo cai para 30 quadros por segundo enquanto a tela escurece.",
     "In the original the game drops to 30 frames per second while the screen darkens.",
     "En el original el juego baja a 30 cuadros por segundo mientras la pantalla se oscurece."},

    /* painel de desempenho */
    {"JOGO   %5.1f Q/S", "GAME   %5.1f F/S", "JUEGO  %5.1f C/S"},
    {"IMAGEM %5.1f /S", "IMAGE  %5.1f /S", "IMAGEN %5.1f /S"},
    {"EMUL %4.1f MS (%4.1f)", "EMUL %4.1f MS (%4.1f)", "EMUL %4.1f MS (%4.1f)"},
    {"TELA %3d HZ  %5.1f", "SCREEN %3d HZ  %5.1f", "PANTALLA %3d HZ  %5.1f"},

    /* hub */
    {"Configuração do jogo não encontrada.", "Game configuration not found.",
     "No se encontró la configuración del juego."},
    {"Não foi possível ler o arquivo.", "Could not read the file.", "No se pudo leer el archivo."},
    {"Essa não é a ROM esperada: %s.", "This is not the expected ROM: %s.", "Esta no es la ROM esperada: %s."},
    {"Esse jogo ainda não está disponível.", "This game is not available yet.", "Este juego aún no está disponible."},
    {"Escolha o arquivo da ROM.", "Choose the ROM file.", "Elige el archivo de la ROM."},
    {"Arraste o arquivo da ROM para esta janela.", "Drag the ROM file into this window.",
     "Arrastra el archivo de la ROM a esta ventana."},
    {"Escolha um jogo disponível antes de arrastar a ROM.", "Pick an available game before dropping the ROM.",
     "Elige un juego disponible antes de arrastrar la ROM."},
    {"ROM conferida. Toque no jogo para jogar.", "ROM verified. Tap the game to play.",
     "ROM verificada. Toca el juego para jugar."},
    {"ROM conferida. A para jogar.", "ROM verified. Press A to play.", "ROM verificada. A para jugar."},
    {"ROM conferida. Enter para jogar.", "ROM verified. Press Enter to play.", "ROM verificada. Enter para jugar."},
    {"JOGAR", "PLAY", "JUGAR"},
    {"SEM ROM", "NO ROM", "SIN ROM"},
    {"EM BREVE", "SOON", "PRONTO"},
    {"JOGO %d/%d", "GAME %d/%d", "JUEGO %d/%d"},
    {"ROM: FALTANDO", "ROM: MISSING", "ROM: FALTA"},
    {"Esse jogo ainda não tem módulo no hub.", "This game has no module in the hub yet.",
     "Este juego aún no tiene módulo en el hub."},
    {"Toque de novo para jogar.", "Tap again to play.", "Toca de nuevo para jugar."},
    {"Pronto para jogar.", "Ready to play.", "Listo para jugar."},
    {"Confirme para escolher o arquivo da ROM.", "Confirm to choose the ROM file.",
     "Confirma para elegir el archivo de la ROM."},
    {"Arraste o arquivo da ROM para a janela.", "Drag the ROM file into the window.",
     "Arrastra el archivo de la ROM a la ventana."},
    {"Carregando o disco", "Loading the disc", "Cargando el disco"},
    {"Aguarde um instante...", "Please wait a moment...", "Espera un momento..."},
    {"Escolha o arquivo .bin do disco.", "Choose the disc's .bin file.", "Elige el archivo .bin del disco."},
    {"Arraste o .cue ou o .bin do disco para a janela.", "Drag the disc's .cue or .bin into the window.",
     "Arrastra el .cue o el .bin del disco a la ventana."},
    {"Recompilações estáticas da série X", "Static recompilations of the X series",
     "Recompilaciones estáticas de la serie X"},

    /* menu: seções e itens */
    {"Opções", "Options", "Opciones"},
    {"Geral", "General", "General"},
    {"Idioma", "Language", "Idioma"},
    {"Vídeo", "Video", "Vídeo"},
    {"Filtro", "Filter", "Filtro"},
    {"Proporção", "Aspect ratio", "Proporción"},
    {"Escala inteira", "Integer scale", "Escala entera"},
    {"Curvatura (CRT)", "Curvature (CRT)", "Curvatura (CRT)"},
    {"Mostrar desempenho", "Show performance", "Mostrar rendimiento"},
    {"Tela cheia", "Fullscreen", "Pantalla completa"},
    {"Jogo", "Game", "Juego"},
    {"Dificuldade", "Difficulty", "Dificultad"},
    {"Melhorias", "Enhancements", "Mejoras"},
    {"Itens da fase", "Stage items", "Objetos de la fase"},
    {"Com widescreen: na margem, o que falta pegar na fase.", "With widescreen: what is left to collect in the stage, in the margin.",
     "Con widescreen: en el margen, lo que falta recoger en la fase."},
    {"Sprites sem limite", "Unlimited sprites", "Sprites sin límite"},
    {"Mostra todos os sprites de cada linha: nada some nas cenas cheias.",
     "Shows every sprite on each line: nothing vanishes in busy scenes.",
     "Muestra todos los sprites de cada línea: nada desaparece en escenas llenas."},
    {"Salvamento automático", "Auto-save", "Guardado automático"},
    {"Aprimoramentos visuais", "Visual enhancements", "Mejoras visuales"},
    {"Brilho dos tiros", "Shot glow", "Brillo de los disparos"},
    {"Os tiros do X brilham com a própria cor e deixam rastro.", "X's shots glow in their own color and leave a trail.",
     "Los disparos de X brillan con su propio color y dejan estela."},
    {"Cores", "Colors", "Colores"},
    {"Vivo", "Vivid", "Vivo"},
    {"TV: meios-tons mais escuros, como numa TV de tubo. Vivo: cores mais fortes.",
     "TV: darker midtones, like a tube TV. Vivid: stronger colors.",
     "TV: medios tonos más oscuros, como en un tubo. Vivo: colores más intensos."},
    {"Brilho dos inimigos", "Enemy glow", "Brillo de los enemigos"},
    {"Tiros dos inimigos, explosões e itens também brilham.", "Enemy shots, explosions and items glow too.",
     "Los disparos enemigos, las explosiones y los objetos también brillan."},
    {"Aura da carga", "Charge aura", "Aura de carga"},
    {"Enquanto o tiro carrega, o X brilha em volta na cor da carga.", "While the shot charges, X glows around in the charge color.",
     "Mientras el disparo se carga, X brilla alrededor con el color de la carga."},
    {"Rastro do dash", "Dash trail", "Estela del dash"},
    {"No dash, imagens do X ficam para trás.", "When dashing, images of X are left behind.",
     "Al hacer dash, imágenes de X quedan atrás."},
    {"Luz no cenário", "Scene lighting", "Luz en el escenario"},
    {"Cenário que brilha", "Glowing scenery", "Escenario brillante"},
    {"Profundidade", "Depth", "Profundidad"},
    {"Sombra do X", "X's shadow", "Sombra de X"},
    {"Tiros e explosões perto do X projetam a sombra dele no cenário.",
     "Shots and explosions near X cast his shadow on the scenery.",
     "Los disparos y las explosiones cerca de X proyectan su sombra en el escenario."},
    {"O fundo distante fica suave e enevoado, como se estivesse longe.",
     "The distant background turns soft and hazy, as if far away.",
     "El fondo lejano se ve suave y brumoso, como si estuviera lejos."},
    {"Lava, fios e luzes do cenário brilham em algumas fases.",
     "Lava, wires and lights in the scenery glow in some stages.",
     "La lava, los cables y las luces del escenario brillan en algunas fases."},
    {"Tiros, carga e explosões iluminam o cenário em volta.", "Shots, charge and explosions light up the scenery around them.",
     "Los disparos, la carga y las explosiones iluminan el escenario alrededor."},
    {"Desligado", "Off", "Apagado"},
    {"Suave", "Soft", "Suave"},
    {"Forte", "Strong", "Fuerte"},
    {"Grava o progresso ao pegar um item e ao vencer um chefe.", "Saves your progress when you get an item and when you beat a boss.",
     "Guarda el progreso al recoger un objeto y al vencer a un jefe."},
    {"Grava o progresso ao pegar um item e ao terminar uma fase.", "Saves your progress when you get an item and when you finish a stage.",
     "Guarda el progreso al recoger un objeto y al terminar una fase."},
    /* lugares dos save states */
    {"Este lugar está vazio.", "This slot is empty.", "Este espacio está vacío."},
    {"Já tem um estado aqui. Confirme de novo para trocar.", "This slot is in use. Confirm again to replace it.",
     "Ya hay un estado aquí. Confirma otra vez para cambiarlo."},
    {"Não deu para carregar o estado.", "Could not load the state.", "No se pudo cargar el estado."},
    {"Sem imagem", "No picture", "Sin imagen"},
    {"Vazio", "Empty", "Vacío"},
    {"TOQUE: escolher   DE NOVO: confirmar   MENU: voltar", "TAP: select   AGAIN: confirm   MENU: back",
     "TOCA: elegir   OTRA VEZ: confirmar   MENÚ: volver"},
    {"DIRECIONAL: escolher   A: confirmar   B: voltar", "D-PAD: select   A: confirm   B: back",
     "CRUCETA: elegir   A: confirmar   B: volver"},
    {"SETAS: escolher   ENTER: confirmar   ESC: voltar", "ARROWS: select   ENTER: confirm   ESC: back",
     "FLECHAS: elegir   ENTER: confirmar   ESC: volver"},

    /* rebobinar e vibração */
    {"Rebobinar", "Rewind", "Rebobinar"},
    {"Segure R no teclado ou L2 no controle para voltar no tempo.", "Hold R on the keyboard or L2 on the gamepad to go back in time.",
     "Mantén R en el teclado o L2 en el mando para volver en el tiempo."},
    {"Vibração", "Rumble", "Vibración"},
    {"O controle vibra no dano, no tiro carregado e nas explosões.", "The gamepad rumbles on damage, charged shots and explosions.",
     "El mando vibra con el daño, el tiro cargado y las explosiones."},

    /* botões */
    {"Botões", "Buttons", "Botones"},
    {"Escolha a tecla e o botão do controle de cada comando.", "Choose the key and gamepad button for each command.",
     "Elige la tecla y el botón del mando para cada comando."},
    {"Teclado", "Keyboard", "Teclado"},
    {"Cima", "Up", "Arriba"},
    {"Baixo", "Down", "Abajo"},
    {"Esquerda", "Left", "Izquierda"},
    {"Direita", "Right", "Derecha"},
    {"Pulo", "Jump", "Salto"},
    {"Tiro", "Shot", "Disparo"},
    {"Corrida", "Dash", "Impulso"},
    {"Arma anterior", "Previous weapon", "Arma anterior"},
    {"Próxima arma", "Next weapon", "Arma siguiente"},
    {"Pausa", "Pause", "Pausa"},
    {"Segurar", "Hold", "Mantener"},
    {"Restaurar os padrões", "Restore defaults", "Restaurar valores"},
    {"Aperte o botão do controle.", "Press the gamepad button.", "Pulsa el botón del mando."},
    {"Aperte a tecla. Esc cancela.", "Press the key. Esc cancels.", "Pulsa la tecla. Esc cancela."},
    {"TOQUE: escolher   DE NOVO: trocar   MENU: voltar", "TAP: select   AGAIN: change   MENU: back",
     "TOCA: elegir   OTRA VEZ: cambiar   MENÚ: volver"},
    {"DIRECIONAL: escolher   A: trocar   B: voltar", "D-PAD: select   A: change   B: back",
     "CRUCETA: elegir   A: cambiar   B: volver"},
    {"SETAS: escolher   ENTER: trocar   ESC: voltar", "ARROWS: select   ENTER: change   ESC: back",
     "FLECHAS: elegir   ENTER: cambiar   ESC: volver"},

    /* treino de chefes */
    {"Treino de chefes", "Boss training", "Práctica de jefes"},
    {"Escolha o chefe e a arma e vá direto para a luta.", "Choose the boss and the weapon and go straight to the fight.",
     "Elige el jefe y el arma y ve directo a la pelea."},
    {"Luta", "Fight", "Pelea"},
    {"Chefe", "Boss", "Jefe"},
    {"Arma", "Weapon", "Arma"},
    {"A primeira arma. As outras também ficam disponíveis.", "The first weapon. The others are available too.",
     "La primera arma. Las otras también están disponibles."},
    {"Equipamento", "Equipment", "Equipo"},
    {"Armadura e corações", "Armor and hearts", "Armadura y corazones"},
    {"Só o X", "X only", "Solo X"},
    {"Começar a luta", "Start the fight", "Empezar la pelea"},
    {"O treino não mexe no jogo salvo.", "Training does not touch your saved game.", "La práctica no toca tu partida guardada."},
    {"%s vencido em %s", "%s defeated in %s", "%s vencido en %s"},
    {"Novo recorde! O anterior era %s.", "New record! The previous one was %s.", "Nuevo récord. El anterior era %s."},
    {"Primeiro recorde deste chefe.", "First record for this boss.", "Primer récord de este jefe."},
    {"Recorde deste chefe: %s.", "Record for this boss: %s.", "Récord de este jefe: %s."},
    {"Lutar de novo", "Fight again", "Pelear de nuevo"},
    {"Outro chefe ou arma", "Another boss or weapon", "Otro jefe o arma"},
    {"Sair do treino", "Leave training", "Salir de la práctica"},
    {"Recomeçar a luta", "Restart the fight", "Reiniciar la pelea"},
    {"Indo até a porta do chefe...", "Going to the boss door...", "Yendo a la puerta del jefe..."},
    {"Escolha a ROM deste jogo primeiro.", "Choose this game's ROM first.", "Primero elige la ROM de este juego."},
    {"Introdução", "Intro stage", "Introducción"},

    {"Salvar estado", "Save state", "Guardar estado"},
    {"Guarda o momento exato do jogo em um de seis lugares (F5: o último usado).",
     "Saves the exact moment in one of six slots (F5: the last one used).",
     "Guarda el momento exacto en uno de seis espacios (F5: el último usado)."},
    {"Carregar estado", "Load state", "Cargar estado"},
    {"Volta a um momento guardado (F8: o último lugar usado).", "Goes back to a saved moment (F8: the last slot used).",
     "Vuelve a un momento guardado (F8: el último espacio usado)."},
    {"Carregar jogo salvo", "Load saved game", "Cargar partida guardada"},
    {"Volta à seleção de fases com o progresso salvo.", "Back to the stage select with the saved progress.",
     "Vuelve a la selección de fases con el progreso guardado."},
    {"Não deu para salvar o estado.", "Could not save the state.", "No se pudo guardar el estado."},
    {"Nenhum jogo salvo.", "No saved game.", "No hay partida guardada."},
    {"Músicas", "Music", "Música"},
    {"Tradução", "Translation", "Traducción"},
    {"Instalar mod", "Install mod", "Instalar mod"},
    {"Abrir pasta de mods", "Open mods folder", "Abrir carpeta de mods"},
    {"Áudio", "Audio", "Audio"},
    {"Volume", "Volume", "Volumen"},
    {"Controle", "Controls", "Control"},
    {"Gamepad", "Gamepad", "Mando"},
    {"Controle na tela", "On-screen controls", "Control en pantalla"},
    {"Vale durante o jogo. O hub e os menus sempre aceitam o toque.",
     "Applies during the game. The hub and the menus always accept touch.",
     "Vale durante el juego. El hub y los menús siempre aceptan el toque."},
    {"Voltar ao jogo", "Back to game", "Volver al juego"},
    {"Fecha o menu e o jogo segue de onde parou.", "Closes the menu; the game goes on from where it stopped.",
     "Cierra el menú y el juego sigue donde se quedó."},
    {"Jogo salvo encontrado", "Saved game found", "Partida guardada encontrada"},
    {"Começar do início", "Start from the beginning", "Empezar desde el principio"},
    {"Vai para o título. O salvamento só é trocado quando o jogo novo salvar.",
     "Goes to the title screen. The save is only replaced when the new game saves.",
     "Va a la pantalla de título. La partida guardada solo se reemplaza cuando el juego nuevo guarde."},
    {"%d de 8 chefes, %d corações, %d sub-tanques, %d peças da armadura.",
     "%d of 8 bosses, %d hearts, %d sub-tanks, %d armor parts.",
     "%d de 8 jefes, %d corazones, %d subtanques, %d piezas de armadura."},
    {"Voltar ao hub", "Back to hub", "Volver al hub"},
    {"Sair do jogo", "Quit game", "Salir del juego"},
    {"Voltar", "Back", "Volver"},

    /* menu: valores */
    {"Não", "No", "No"},
    {"Sim", "Yes", "Sí"},
    {"Automático", "Automatic", "Automático"},
    {"Sempre", "Always", "Siempre"},
    {"Nunca", "Never", "Nunca"},
    {"Nítido", "Sharp", "Nítido"},
    {"Suavizado", "Smooth", "Suavizado"},
    {"Pixel quadrado", "Square pixels", "Píxel cuadrado"},
    {"Esticar", "Stretch", "Estirar"},
    {"Muito fácil", "Very easy", "Muy fácil"},
    {"Fácil", "Easy", "Fácil"},
    {"Difícil", "Hard", "Difícil"},
    {"Pesadelo Maverick", "Maverick Nightmare", "Pesadilla Maverick"},
    {"Pasta msu1", "msu1 folder", "Carpeta msu1"},
    {"Em desenvolvimento: ainda não disponível.", "In development: not available yet.",
     "En desarrollo: aún no disponible."},

    /* mods */
    {"Escolha um .zip (pacote MSU-1 ou tradução), .ips ou .bps.",
     "Choose a .zip (MSU-1 pack or translation), .ips or .bps.",
     "Elige un .zip (paquete MSU-1 o traducción), .ips o .bps."},
    {"Arraste a pasta do mod, o .ips ou o .bps para a janela.", "Drag the mod folder, .ips or .bps into the window.",
     "Arrastra la carpeta del mod, el .ips o el .bps a la ventana."},
    {"Cada pasta ali dentro é um mod; .ips e .bps soltos também.",
     "Each folder in there is a mod; loose .ips and .bps files too.",
     "Cada carpeta ahí dentro es un mod; los .ips y .bps sueltos también."},
    {"Pacotes MSU-1 instalados: %d.", "MSU-1 packs installed: %d.", "Paquetes MSU-1 instalados: %d."},
    {"Nenhum pacote MSU-1. Instale pela engrenagem do jogo no hub.",
     "No MSU-1 pack. Install one from the game's gear in the hub.",
     "Ningún paquete MSU-1. Instala uno desde el engranaje del juego en el hub."},
    {"Patch .ips/.bps na ROM. Vale ao abrir o jogo.", ".ips/.bps patch on the ROM. Applies when the game starts.",
     "Parche .ips/.bps en la ROM. Se aplica al abrir el juego."},
    {"Nenhuma tradução. Instale pela engrenagem do jogo no hub.",
     "No translation. Install one from the game's gear in the hub.",
     "Ninguna traducción. Instala una desde el engranaje del juego en el hub."},
    {"Escolha o arquivo do mod.", "Choose the mod file.", "Elige el archivo del mod."},
    {"Instalar mod de uma pasta", "Install mod from a folder", "Instalar mod desde carpeta"},
    {"Escolha a pasta com os .pcm (MSU-1) ou o patch (.ips/.bps).",
     "Choose the folder with the .pcm (MSU-1) or the patch (.ips/.bps).",
     "Elige la carpeta con los .pcm (MSU-1) o el parche (.ips/.bps)."},
    {"Escolha a pasta do mod.", "Choose the mod folder.", "Elige la carpeta del mod."},
    {"Não foi possível abrir a pasta.", "Could not open the folder.", "No se pudo abrir la carpeta."},
    {"Nada de MSU-1 (.pcm) ou patch (.ips/.bps) ali.", "No MSU-1 (.pcm) or patch (.ips/.bps) in there.",
     "No hay MSU-1 (.pcm) ni parche (.ips/.bps) ahí."},
    {"Não foi possível copiar o mod.", "Could not copy the mod.", "No se pudo copiar el mod."},
    {"Mod instalado: %s (%s).", "Mod installed: %s (%s).", "Mod instalado: %s (%s)."},
    {"1 faixa", "1 track", "1 pista"},
    {"%d faixas", "%d tracks", "%d pistas"},
    {"patch", "patch", "parche"},
    {"Tradução não encontrada: %s.", "Translation not found: %s.", "Traducción no encontrada: %s."},
    {"patch inválido ou corrompido", "invalid or corrupted patch", "parche inválido o dañado"},
    {"patch feito para outra versão da ROM", "patch made for another ROM version",
     "parche hecho para otra versión de la ROM"},
    {"ROM resultante grande demais", "resulting ROM too large", "ROM resultante demasiado grande"},
    {"sem memória ou sem espaço para gravar", "out of memory or disk space", "sin memoria o sin espacio para grabar"},
    {"cancelado", "cancelled", "cancelado"},
    {"não foi possível ler a ROM", "could not read the ROM", "no se pudo leer la ROM"},
    {"Não foi possível gravar a ROM com o patch.", "Could not write the patched ROM.",
     "No se pudo guardar la ROM con el parche."},
};
#define TR_N ((int)(sizeof(k_tr) / sizeof(k_tr[0])))

const char *const i18n_values[] = {"auto", "pt", "en", "es", NULL};
const char *const i18n_labels[] = {"Automático", "Português", "English", "Español", NULL};

static Lang s_lang = LANG_PT;

/* Tabela de espalhamento pelo texto em português, montada na primeira vez. */
#define SLOTS 1024
static int16_t s_slot[SLOTS]; /* índice + 1; 0 = vazio */
static int s_ready;

static uint32_t hash(const char *s) {
  uint32_t h = 2166136261u;
  for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
  return h;
}

static void build(void) {
  for (int i = 0; i < TR_N; i++) {
    uint32_t k = hash(k_tr[i].pt) & (SLOTS - 1);
    while (s_slot[k]) k = (k + 1) & (SLOTS - 1);
    s_slot[k] = (int16_t)(i + 1);
  }
  s_ready = 1;
}

const char *tr(const char *pt) {
  if (!pt || s_lang == LANG_PT || !pt[0]) return pt;
  if (!s_ready) build();
  for (uint32_t k = hash(pt) & (SLOTS - 1); s_slot[k]; k = (k + 1) & (SLOTS - 1)) {
    const TrEntry *e = &k_tr[s_slot[k] - 1];
    if (strcmp(e->pt, pt) == 0) return s_lang == LANG_EN ? e->en : e->es;
  }
  return pt;
}

Lang i18n_detect(void) {
  Lang lang = LANG_EN;
  SDL_Locale *list = SDL_GetPreferredLocales();
  if (list) {
    for (SDL_Locale *l = list; l->language; l++) {
      if (strcmp(l->language, "pt") == 0) lang = LANG_PT;
      else if (strcmp(l->language, "es") == 0) lang = LANG_ES;
      else if (strcmp(l->language, "en") == 0) lang = LANG_EN;
      else continue;
      break;
    }
    SDL_free(list);
  }
  return lang;
}

void i18n_set(const char *value) {
  if (value && strcmp(value, "pt") == 0) s_lang = LANG_PT;
  else if (value && strcmp(value, "en") == 0) s_lang = LANG_EN;
  else if (value && strcmp(value, "es") == 0) s_lang = LANG_ES;
  else s_lang = i18n_detect();
}

Lang i18n_lang(void) { return s_lang; }
