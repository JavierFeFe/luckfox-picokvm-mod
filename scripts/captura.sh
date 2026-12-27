#!/bin/sh
# Foto de la pantalla del equipo conectado, en PNG, por la salida estándar. No
# necesita la web ni corta a quien la esté viendo. Uso, desde otro equipo:
#   ssh root@IP_DEL_KVM /userdata/captura.sh > pantalla.png
# Sale con error si el KVM no recibe imagen.
F=$(mktemp /tmp/captura.XXXXXX) || exit 1
trap 'rm -f "$F"' EXIT
ffmpeg -loglevel error -y -i unix:/var/run/kvm_captura.sock -frames:v 1 -c:v png -f image2pipe - >"$F" 2>/dev/null
[ -s "$F" ] || { echo "sin imagen: ¿equipo encendido y con el HDMI puesto?" >&2; exit 1; }
cat "$F"
