/* O texto do "antes e depois" do modo Reforma: ver mmx6_pages.h. As traduções
 * ficam em core/ui/i18n.c, pelo texto em português. */
#include "mmx6_pages.h"

#include <stddef.h>

static const MenuText k_about[] = {
    {"Para que serve", "Tirar a injustiça do X6 sem tirar o desafio. A regra: o X sem armadura e sem peças termina qualquer caminho obrigatório. Armadura e peça abrem atalhos e segredos."},
    {"Como usar", "Cada mudança tem a sua opção neste menu e vale a partir da próxima vez que uma fase carrega. No modo Original, nada disto existe."},
    {"O que vem junto", "Tudo o que o modo Corrigido liga também vale aqui: Reploids que voltam, sair de qualquer fase, vidas a cada fase, uma peça desde o rank D e o resto da lista mais abaixo no menu."},
    {NULL, NULL},
};
static const MenuText k_amazon[] = {
    {"Antes", "O fosso do meio da caverna de espinhos era largo demais para o X sem armadura, e dois inimigos empurravam você para baixo. Depois dos fossos, a descida era às cegas, para espinhos fora da tela."},
    {"Agora", "Há uma ilha no meio do fosso, e os dois inimigos saíram dali. A descida às cegas termina em chão firme. Os outros fossos e os espinhos continuam."},
    {NULL, NULL},
};
static const MenuText k_north[] = {
    {"Antes", "Os dois primeiros fossos da subida com avalanche tinham espinhos no fundo. Duas passagens da fase e uma da área secreta só se abriam com o Nightmare Fire, e nada avisava."},
    {"Agora", "Neve no lugar desses espinhos: os dois fossos viram abrigo contra a avalanche. As três passagens estão sempre abertas."},
    {NULL, NULL},
};
static const MenuText k_magma[] = {
    {"Antes", "Cinco lutas seguidas com o mesmo anel, e o magma subia pelo poço fora da tela: só se sabia dele quando já era tarde."},
    {"Agora", "Uma luta com o anel, no caminho que você escolher na bifurcação. As duas primeiras salas têm vírus Nightmare. No poço, o magma sobe à vista, logo atrás de você. Na travessia do fim, a maré cobre e descobre as plataformas, e uma ilha no meio fica sempre a salvo."},
    {NULL, NULL},
};
static const MenuText k_recycle[] = {
    {"Antes", "A prensa descia sem aviso nenhum. O barulho dela só tocava quando subia."},
    {"Agora", "Pouco antes de descer, ela faz barulho e a tela treme. Do aviso até a batida passa mais de um segundo e meio. O ritmo e a força são os mesmos do original: aqui a dificuldade fica."},
    {NULL, NULL},
};
static const MenuText k_museum[] = {
    {"Antes", "Os portais sorteavam para que sala levar você. Para resgatar todos os Reploids, só repetindo a fase e torcendo."},
    {"Agora", "Eles levam primeiro às salas onde ainda falta resgatar alguém. Quando não falta ninguém, volta o sorteio."},
    {NULL, NULL},
};
static const MenuText k_inami[] = {
    {"Antes", "A chuva ácida tirava um ponto de vida a cada 3 segundos e podia matar. Os alvos que a desligam pediam muitos tiros. Nos vãos estreitos havia espinhos no teto, bem onde se pula."},
    {"Agora", "A chuva tira um ponto a cada 6 segundos e para no último: sozinha, não mata. Os alvos têm metade da resistência. Os espinhos do teto saíram dos vãos; a queda continua lá."},
    {NULL, NULL},
};
static const MenuText k_laser[] = {
    {"Antes", "Na área secreta, dois Reploids esperavam em cima de colunas estreitas cercadas de espinhos."},
    {"Agora", "As colunas viram um piso só, sem espinhos. Os interruptores e o caminho de baixo da fase não mudaram: o X passa por esse caminho sem armadura nem peças."},
    {NULL, NULL},
};
static const MenuText k_labs[] = {
    {"Antes", "Na rota do Zero, a última prensa encostava no chão, sem nenhum lugar para se abrigar. Só escapava quem ficasse pendurado dentro de um fosso, e o jogo não ensina isso."},
    {"Agora", "Ela para um pouco antes do chão, como a segunda prensa: agachado você está a salvo, em pé não. Todas avisam antes de descer, com barulho e tremor."},
    {NULL, NULL},
};
static const MenuText k_rescue[] = {
    {"Antes", "Um vírus podia pegar o Reploid antes de você ter tempo de chegar. O infectado estava perdido, com a peça ou a vida que carregava."},
    {"Agora", "Com o Reploid à vista, o vírus espera 6 segundos antes de poder agarrá-lo. Se ele for infectado, vença-o: ele volta ao lugar onde estava, são e com o que carregava, e nenhum vírus o pega de novo."},
    {NULL, NULL},
};
static const MenuText k_nightmare[] = {
    {"Antes", "Visitar uma fase põe um efeito em outras, e o jogo não dizia qual, de onde vinha nem como enfrentar. O escuro (Dark) deixava duas fases quase impossíveis de enxergar."},
    {"Agora", "O efeito só aparece quando você tem a arma que o enfrenta. No menu dá para mudar para sempre ou nunca. Enquanto ele está na fase, as almas valem o dobro.\nUm aviso na escolha de fase e no começo de cada uma diz que efeito é, de onde vem e com que arma se enfrenta.\nO escuro é bem mais claro, e com a Ray Arrow em punho quase some."},
    {NULL, NULL},
};
static const MenuText k_effects[] = {
    {"Bug", "Vem de Amazon Area. Aparece em Magma Area e Laser Institute. Arma: Yammar Option."},
    {"Ice", "Vem de North Pole Area. Aparece em Recycle Lab. Arma: Ice Burst (Zero: Hyoroga)."},
    {"Fire", "Vem de Magma Area. Aparece em North Pole Area e Weapon Center. Arma: Magma Blade (Zero: Shoenzan)."},
    {"Iron", "Vem de Recycle Lab. Aparece em Magma Area, Central Museum e Weapon Center. Arma: Metal Anchor (Zero: Rakukojin)."},
    {"Cube", "Vem de Central Museum. Aparece em Recycle Lab e Laser Institute. Arma: Ground Dash (Zero: Sentsuizan)."},
    {"Rain", "Vem de Inami Temple. Aparece em Amazon Area e Central Museum. Arma: Meteor Rain (Zero: Ensuizan)."},
    {"Mirror", "Vem de Laser Institute. Aparece em North Pole Area e Inami Temple. Arma: Guard Shell."},
    {"Dark", "Vem de Weapon Center. Aparece em Amazon Area e Inami Temple. Arma: Ray Arrow (Zero: Rekkoha)."},
    {NULL, NULL},
};
static const MenuText k_highmax[] = {
    {"Antes", "O buster não tirava vida dele, nem carregado, nem com a guarda aberta. Os outros ataques só feriam nos 2 segundos depois de um golpe forte. O jogo não dava pista nenhuma."},
    {"Agora", "O tiro carregado, os golpes carregados e as técnicas do Zero tiram um pouco de vida e abrem a guarda dele. Nesses 2 segundos, tudo tira mais, até o tiro simples. Com ele em guarda, o tiro simples continua sem efeito."},
    {NULL, NULL},
};
static const MenuText k_bosses[] = {
    {"Lutas que se arrastavam", "Um terço de vida a menos para o anel da Magma Area, a Nightmare Mother e o Gate. Um quinto a menos para o Infinity Mijinion."},
    {"Lutas curtas demais", "Commander Yammark e Ground Scaravich, os dois mais fáceis, ganham cerca de um quinto de vida."},
    {"O que não muda", "Os golpes, os padrões e o dano que eles causam. Os outros chefes ficam como no original."},
    {NULL, NULL},
};
static const MenuText k_ranks[] = {
    {"Antes", "O rank PA pedia 5000 almas e o UH, 9999. O Zero Nightmare de nível 4, que dá a armadura preta do Zero, só aparece com o PA, mas some do jogo com 3000 almas: ninguém chegava a ele."},
    {"Agora", "PA com 2000 almas e UH com 4000. Entre 2000 e 3000 almas, o Zero Nightmare de nível 4 pode ser enfrentado. Os outros ranks não mudam."},
    {NULL, NULL},
};

const MenuPage mmx6_reform_pages[] = {
    {"O modo Reforma", k_about},
    {"Amazon Area", k_amazon},
    {"North Pole Area", k_north},
    {"Magma Area", k_magma},
    {"Recycle Lab", k_recycle},
    {"Central Museum", k_museum},
    {"Inami Temple", k_inami},
    {"Laser Institute", k_laser},
    {"Secret Lab 2", k_labs},
    {"Resgate dos Reploids", k_rescue},
    {"O Nightmare", k_nightmare},
    {"Os oito efeitos", k_effects},
    {"High Max", k_highmax},
    {"A vida dos chefes", k_bosses},
    {"Ranks e Zero Nightmare", k_ranks},
    {NULL, NULL},
};
