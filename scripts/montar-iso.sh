#!/bin/sh
# Monta una imagen en el disco virtual del KVM sin pasar por la web (que solo
# lee de la MicroSD). Uso:
#   montar-iso.sh /userdata/picokvm/share/x.iso        como CD-ROM
#   montar-iso.sh /userdata/picokvm/share/x.img disco  como disco de solo lectura
#   montar-iso.sh                             expulsa la imagen
# No sobrevive a un reinicio del KVM (la app solo recuerda las imágenes montadas
# desde la web).
L=/sys/kernel/config/usb_gadget/kvm/functions/mass_storage.usb0/lun.0

# Expulsar primero: cdrom y ro solo se cambian sin imagen enganchada.
echo "" >"$L/file" || { echo "el equipo tiene el disco bloqueado; no se puede expulsar" >&2; exit 1; }
[ -n "$1" ] || { echo "expulsada"; exit 0; }
[ -f "$1" ] || { echo "no existe: $1" >&2; exit 1; }

if [ "$2" = "disco" ]; then echo 0 >"$L/cdrom"; else echo 1 >"$L/cdrom"; fi
echo 1 >"$L/ro"
echo "$1" >"$L/file"
echo "montada: $(cat "$L/file") (cdrom=$(cat "$L/cdrom"))"
