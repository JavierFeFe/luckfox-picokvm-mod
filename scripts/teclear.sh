#!/bin/sh
# Teclea un texto en el equipo conectado escribiendo informes HID en
# /dev/hidg0, con la distribución ESPAÑOLA del equipo. Uso:
#   teclear.sh 'texto'        teclea el texto
#   teclear.sh -n 'texto'     y pulsa Intro al final
#   teclear.sh -k alt+f2      pulsa una combinación (alt, ctrl, shift + tecla)
D=/dev/hidg0

rep() { # rep MOD KEY
	printf "\\$(printf %03o "$1")\\0\\$(printf %03o "$2")\\0\\0\\0\\0\\0" >$D
	printf '\0\0\0\0\0\0\0\0' >$D
}

# Modificadores: 0x02 Mayús izq., 0x04 Alt izq., 0x01 Ctrl izq., 0x40 AltGr.
tecla() { # tecla CARÁCTER -> "MOD KEY"
	c=$1
	case "$c" in
	[a-z]) k=$(printf %d "'$c"); echo "0 $((k - 97 + 4))" ;;
	[A-Z]) k=$(printf %d "'$c"); echo "2 $((k - 65 + 4))" ;;
	[1-9]) echo "0 $((c + 29))" ;;
	0) echo "0 39" ;;
	' ') echo "0 44" ;;
	.) echo "0 55" ;; :) echo "2 55" ;;
	,) echo "0 54" ;; ';') echo "2 54" ;;
	-) echo "0 56" ;; _) echo "2 56" ;;
	/) echo "2 36" ;;
	'|') echo "64 30" ;;
	'<') echo "0 100" ;; '>') echo "2 100" ;;
	=) echo "2 39" ;;
	'"') echo "2 31" ;;
	"'") echo "0 45" ;;
	+) echo "0 48" ;; '*') echo "2 48" ;;
	'$') echo "2 33" ;; '&') echo "2 35" ;;
	'(') echo "2 37" ;; ')') echo "2 38" ;;
	'#') echo "64 32" ;; '~') echo "64 33" ;;
	'[') echo "64 47" ;; ']') echo "64 48" ;;
	'{') echo "64 52" ;; '}') echo "64 49" ;;
	'!') echo "2 30" ;; '?') echo "2 45" ;;
	'%') echo "2 34" ;; '@') echo "64 31" ;;
	*) echo "" ;;
	esac
}

if [ "$1" = "-k" ]; then
	mod=0; key=
	for p in $(echo "$2" | tr + ' '); do
		case $p in
		ctrl) mod=$((mod | 1)) ;; shift) mod=$((mod | 2)) ;; alt) mod=$((mod | 4)) ;;
		f[1-9]) key=$((${p#f} + 57)) ;; f1[0-2]) key=$((${p#f} + 57)) ;;
		enter) key=40 ;; del) key=76 ;; esc) key=41 ;; tab) key=43 ;; up) key=82 ;; down) key=81 ;;
		left) key=80 ;; right) key=79 ;; pgup) key=75 ;; pgdn) key=78 ;;
		[a-z]) key=$(($(printf %d "'$p") - 93)) ;;
		esac
	done
	rep $mod ${key:-0}
	exit
fi

intro=0
[ "$1" = "-n" ] && { intro=1; shift; }
texto=$1
while [ -n "$texto" ]; do
	c=${texto%"${texto#?}"}
	texto=${texto#?}
	mk=$(tecla "$c")
	[ -n "$mk" ] || { echo "sin tecla para «$c»" >&2; continue; }
	rep $mk
done
[ $intro = 1 ] && rep 0 40
exit 0
