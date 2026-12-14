# Script de controle reproduzível para o X1 (snesrecomp SNESRECOMP_PAD_SCRIPT).
# Uso: . games/mmx1/scripts/pad_intro.sh   (define e exporta a variável)
#
# Título -> menu -> GAME START -> fase de introdução andando para a direita,
# pulando e atirando até o quadro 9000. Os START extras em 2000-2400 cobrem a
# deriva de tempo do modo on, em que o menu pode abrir alguns quadros depois.
# Os quadros valem para a ROM base do rom.toml.
PAD="900:START 1550:START 1650:START 2000:START 2200:START 2400:START"
for f in $(seq 2400 120 9000); do
  PAD="$PAD $f-$((f+100)):RIGHT $((f+10)):B $((f+30)):Y $((f+60)):Y $((f+80)):B"
done
export SNESRECOMP_PAD_SCRIPT="$PAD"
