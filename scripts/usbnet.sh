#!/bin/sh
# Red compartida por USB con el equipo conectado al PicoKVM.
#
# La tarjeta de red (función NCM, ncm.usb0) la crea y la mantiene el propio
# kvm_app, recompilado con la red como dispositivo USB suyo
# (usb_devices.network). Este script solo pone
# encima: 172.30.30.1/24 en el lado del KVM, DHCP para el equipo (siempre la
# .2 para Linux) y NAT hacia eth0, más el corte a mano desde la pantalla.
#
# Historia (2026-12-08): antes este script añadía la NCM por su cuenta
# reconectando el USB, y kvm_app, que rehace el USB entero cuando quiere y
# borra lo que no es suyo, entraba en bucles. Con la NCM dentro de kvm_app
# eso desaparece.
G=/sys/kernel/config/usb_gadget/kvm
F=$G/functions/ncm.usb0
LOG=/tmp/usbnet.log
log() { echo "$(date '+%F %T') $*" >>$LOG; }

red() {
	IF=$(cat "$F/ifname" 2>/dev/null)
	[ -n "$IF" ] && ip link show "$IF" >/dev/null 2>&1 || return 1
	ip addr replace 172.30.30.1/24 dev "$IF"
	ip link set "$IF" up
	echo 1 >/proc/sys/net/ipv4/ip_forward
	iptables -t nat -C POSTROUTING -s 172.30.30.0/24 -o eth0 -j MASQUERADE 2>/dev/null ||
		iptables -t nat -A POSTROUTING -s 172.30.30.0/24 -o eth0 -j MASQUERADE
	dhcp "$IF"
	lan "$IF"
}

# Red compartida cortada a mano (FLAG, que crean o borran la casilla RED
# de la pantalla y el botón «Shared Network» de la web): no sale nada del equipo
# hacia la red. Sigue con su IP y con acceso al propio KVM.
FLAG=/userdata/lan-virtual.off
lan() {
	if [ -e $FLAG ]; then
		iptables -C FORWARD -i "$1" -j DROP 2>/dev/null || {
			iptables -I FORWARD 1 -i "$1" -j DROP
			log "red compartida cortada a mano"
		}
	elif iptables -D FORWARD -i "$1" -j DROP 2>/dev/null; then
		log "red compartida activada"
	fi
}

# DHCP para el equipo conectado con el udhcpd del busybox-static de Debian
# (el busybox del firmware no lo trae). Rango y no una sola IP: el mismo
# equipo pide con otra MAC según el sistema (Windows ignora host_addr y Linux
# no), y una sola dirección queda reservada al primero durante la concesión.
# Linux (la MAC host_addr fija de kvm_app) recibe siempre la .2.
BB=/userdata/bin/busybox-debian
dhcp() {
	[ -x $BB ] || return 0
	[ -f /tmp/udhcpd.pid ] && kill -0 "$(cat /tmp/udhcpd.pid)" 2>/dev/null && return 0
	cat >/tmp/udhcpd.conf <<EOF
start 172.30.30.3
end 172.30.30.20
interface $1
max_leases 19
lease_file /tmp/udhcpd.leases
pidfile /tmp/udhcpd.pid
option subnet 255.255.255.0
option router 172.30.30.1
option dns 1.1.1.1 9.9.9.9
option lease 86400
static_lease 02:4b:56:4d:00:02 172.30.30.2
EOF
	touch /tmp/udhcpd.leases
	$BB udhcpd /tmp/udhcpd.conf && log "udhcpd en $1"
}

# Una sola copia vigilando.
PIDF=/tmp/usbnet.pid
if [ -f $PIDF ] && kill -0 "$(cat $PIDF)" 2>/dev/null; then exit 0; fi
echo $$ >$PIDF

avisado=0
while :; do
	if red; then
		avisado=0
	elif [ $avisado = 0 ]; then
		log "sin la tarjeta de red de kvm_app (¿usb_devices.network desactivado o kvm_app oficial?)"
		avisado=1
	fi
	# Cada 2 s: el corte a mano desde la pantalla se nota enseguida.
	sleep 2
done
