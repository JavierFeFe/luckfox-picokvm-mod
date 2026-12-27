#!/bin/sh
# Mueve el ratón del equipo conectado y pulsa, escribiendo informes HID en
# /dev/hidg1. X e Y son píxeles de la foto de captura.sh (0 0 = arriba a la
# izquierda). Uso:
#   raton.sh mover X Y
#   raton.sh clic X Y            también: doble X Y, derecho X Y
#   raton.sh arrastrar X Y X2 Y2
#   raton.sh rueda N [X Y]       N pasos: positivo sube, negativo baja
# Con otra resolución que no sea 1920x1080: RES=1280x720 raton.sh …
D=/dev/hidg1
RES=${RES:-1920x1080}
W=${RES%x*}; H=${RES#*x}

uso() { sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2; }
num() { for v; do case "$v" in "" | *[!0-9]*) uso ;; esac; done; }
num "$W" "$H"
[ "$W" -gt 1 ] && [ "$H" -gt 1 ] || uso

# Sin equipo al otro lado, escribir en el ratón se queda esperando.
[ "$(cat /sys/class/udc/*/state)" = configured ] || { echo "no hay equipo conectado por USB" >&2; exit 1; }

oct() { printf '\\%03o' "$1"; }
punto() { # punto BOTONES X Y
	[ "$2" -lt "$W" ] && [ "$3" -lt "$H" ] || { echo "fuera de la pantalla ($RES): $2 $3" >&2; exit 2; }
	x=$(($2 * 32767 / (W - 1))); y=$(($3 * 32767 / (H - 1)))
	printf "$(oct 1)$(oct "$1")$(oct $((x & 255)))$(oct $((x >> 8)))$(oct $((y & 255)))$(oct $((y >> 8)))" >$D || exit 1
	usleep 40000
}
pulsar() { punto 0 "$2" "$3"; punto "$1" "$2" "$3"; punto 0 "$2" "$3"; }

orden=$1
[ $# -gt 0 ] && shift
case "$orden" in
mover) num "$1" "$2"; punto 0 "$1" "$2" ;;
clic) num "$1" "$2"; pulsar 1 "$1" "$2" ;;
derecho) num "$1" "$2"; pulsar 2 "$1" "$2" ;;
doble) num "$1" "$2"; pulsar 1 "$1" "$2"; pulsar 1 "$1" "$2" ;;
arrastrar)
	num "$1" "$2" "$3" "$4"
	punto 0 "$1" "$2"; punto 1 "$1" "$2"
	i=1
	while [ $i -le 10 ]; do
		punto 1 $(($1 + ($3 - $1) * i / 10)) $(($2 + ($4 - $2) * i / 10))
		i=$((i + 1))
	done
	punto 0 "$3" "$4"
	;;
rueda)
	n=${1#-}; num "$n"
	paso=1; [ "$n" = "$1" ] || paso=255
	[ $# -lt 3 ] || { num "$2" "$3"; punto 0 "$2" "$3"; }
	while [ "$n" -gt 0 ]; do printf "$(oct 2)$(oct $paso)" >$D || exit 1; usleep 40000; n=$((n - 1)); done
	;;
*) uso ;;
esac
