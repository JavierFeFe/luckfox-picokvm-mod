#!/bin/sh
# Como teclear.sh, pero con la distribución ESTADOUNIDENSE (para la BIOS, GRUB y
# el instalador de Debian antes de elegir teclado). Uso: teclear-us.sh [-n] 'texto'
D=/dev/hidg0

rep() { # rep MOD KEY
	printf "\\$(printf %03o "$1")\\0\\$(printf %03o "$2")\\0\\0\\0\\0\\0" >$D
	printf '\0\0\0\0\0\0\0\0' >$D
}

tecla() {
	c=$1
	case "$c" in
	[a-z]) k=$(printf %d "'$c"); echo "0 $((k - 97 + 4))" ;;
	[A-Z]) k=$(printf %d "'$c"); echo "2 $((k - 65 + 4))" ;;
	[1-9]) echo "0 $((c + 29))" ;;
	0) echo "0 39" ;;
	' ') echo "0 44" ;;
	-) echo "0 45" ;; _) echo "2 45" ;;
	=) echo "0 46" ;; +) echo "2 46" ;;
	.) echo "0 55" ;; '>') echo "2 55" ;;
	,) echo "0 54" ;; '<') echo "2 54" ;;
	/) echo "0 56" ;; '?') echo "2 56" ;;
	';') echo "0 51" ;; :) echo "2 51" ;;
	"'") echo "0 52" ;; '"') echo "2 52" ;;
	'[') echo "0 47" ;; ']') echo "0 48" ;;
	'\') echo "0 49" ;; '|') echo "2 49" ;;
	'!') echo "2 30" ;; '@') echo "2 31" ;; '#') echo "2 32" ;; '$') echo "2 33" ;;
	'%') echo "2 34" ;; '&') echo "2 36" ;; '*') echo "2 37" ;;
	'(') echo "2 38" ;; ')') echo "2 39" ;; '~') echo "2 53" ;;
	*) echo "" ;;
	esac
}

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
