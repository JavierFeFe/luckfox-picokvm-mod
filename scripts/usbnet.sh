#!/bin/sh
# Red compartida por USB con el equipo conectado al PicoKVM.
#
# La tarjeta de red (función NCM, ncm.usb0) la crea y la mantiene el propio
# kvm_app, recompilado con la red como dispositivo USB suyo
# (usb_devices.network). Este script solo pone
# encima: 172.30.30.1/24 en el lado del KVM, DHCP para el equipo (siempre la
# .2 para Linux) y NAT hacia eth0, más el corte a mano desde la pantalla.
#
# Dos modos, que se cambian desde la web o con una pulsación larga en NET:
#   puente (el de por defecto): el equipo es uno más de la red local; el router le
#     da la IP (la pide /userdata/bin/puente) y el KVM contesta por él (proxy ARP;
#     su kernel no trae puentes de red).
#   NAT (con la marca $NAT): el equipo queda detrás del KVM, con IP 172.30.30.x.
# Si en modo puente el router no da IP, se pasa solo a NAT (AUTO, que crea
# `puente`) hasta que el equipo se reconecte o reinicie. La 172.30.30.1 y el NAT se quedan en los dos
# modos: por ahí se instala (preseed) y se llega si el router no da IP.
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
	rm -f $CAMBIO # la de la vuelta anterior: da tiempo a que vuelva el enlace
	auto_fin "$IF"
	antes=$MODO
	if [ -e $NAT ] || [ -e $AUTO ]; then MODO=nat; else MODO=puente; fi
	if [ $MODO = puente ]; then
		puente_on "$IF"
	else
		puente_off "$IF"
		dhcp "$IF"
		nombre_dhcp "$IF"
	fi
	[ -n "$antes" ] && [ "$antes" != $MODO ] && repedir_ip "$IF"
	alias_equipo
	lan "$IF"
}

NAT=/userdata/lan-nat.on   # la crean y la borran la web y la pantalla
AUTO=/tmp/usbnet.auto      # NAT porque el router no da IP
CAMBIO=/tmp/usbnet.cambio  # cambiando de modo: la pantalla y la web no lo dan por caído
PUENTE=/userdata/bin/puente
MODO=
con_enlace() { ip link show "$1" 2>/dev/null | grep -q LOWER_UP; }

# El equipo solo pide otra IP si ve caer la red.
repedir_ip() {
	log "modo $MODO$([ ! -e $AUTO ] || echo " (automático: $(cat $AUTO))")"
	: >$CAMBIO
	ip link set "$1" down
	sleep 3
	ip link set "$1" up
	sleep 1
	CORTES=
}

# El paso automático a NAT dura lo que la conexión del equipo: al volver a
# conectarse o reiniciarse, se prueba otra vez el puente. Se cuentan los cortes,
# que entre dos vueltas pueden pasar sin verse; una tarjeta nueva (kvm_app rehace
# el USB) también cuenta como otra conexión.
CORTES=
cortes() { echo "$(ip -o link show "$1" | cut -d: -f1)/$(cat "/sys/class/net/$1/carrier_down_count" 2>/dev/null)"; }
auto_fin() {
	[ -x $PUENTE ] || { echo "falta $PUENTE" >$AUTO && return; }
	[ -e $AUTO ] || { CORTES= && return; }
	[ "$MODO" = nat ] || return # aún no se ha aplicado
	if [ -z "$CORTES" ]; then
		CORTES=$(cortes "$1")
	elif [ "$(cortes "$1")" != "$CORTES" ]; then
		rm -f $AUTO
		log "el equipo se ha reconectado: se vuelve a probar el puente"
	fi
}

NOMBRE=/tmp/equipo.nombre # para la pantalla; en modo puente lo escribe `puente`
poner() { [ "$(cat "$2")" = "$1" ] || echo "$1" >"$2"; }
puente_on() {
	VISTO=-
	if [ -f /tmp/udhcpd.pid ]; then # un solo servidor de DHCP en usb0
		kill "$(cat /tmp/udhcpd.pid)" 2>/dev/null
		rm -f /tmp/udhcpd.pid
	fi
	for i in eth0 "$1"; do
		poner 1 /proc/sys/net/ipv4/conf/$i/proxy_arp
		poner 0 /proc/sys/net/ipv4/neigh/$i/proxy_delay
	done
	pidof puente >/dev/null || {
		setsid $PUENTE </dev/null >/dev/null 2>&1 &
		log "modo puente en $1"
	}
}
puente_off() {
	pidof puente >/dev/null && {
		killall puente
		log "modo puente desactivado"
	}
	for i in eth0 "$1"; do poner 0 /proc/sys/net/ipv4/conf/$i/proxy_arp; done
}

# En modo puente, la 172.30.30.2 del equipo sigue valiendo DESDE el KVM (los
# alias de SSH que saltan por él): se traduce a la IP que tenga.
ALIAS=
alias_equipo() {
	ip=$(cat /tmp/puente.ip 2>/dev/null)
	[ "$ip" = "$ALIAS" ] && return
	[ -n "$ALIAS" ] && iptables -t nat -D OUTPUT -d 172.30.30.2 -j DNAT --to-destination "$ALIAS"
	[ -n "$ip" ] && iptables -t nat -A OUTPUT -d 172.30.30.2 -j DNAT --to-destination "$ip"
	ALIAS=$ip
	log "IP del equipo en la red local: ${ip:-ninguna}"
}

# Red compartida cortada a mano (FLAG, que crean o borran la casilla NET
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
# Linux (la MAC host_addr, que kvm_app saca del número de serie) recibe
# siempre la .2.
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
static_lease $(tr -d '\0' <"$F/host_addr") 172.30.30.2
EOF
	touch /tmp/udhcpd.leases
	$BB udhcpd /tmp/udhcpd.conf && log "udhcpd en $1"
}

# Cómo se llama el equipo: lo dice al pedir la IP y udhcpd lo guarda con su
# concesión (USR1 le hace escribir el fichero). Solo se mira al cambiar la IP.
VISTO=-
nombre_dhcp() {
	ip=$(awk -v i="$1" '$6 == i && $3 != "0x0" { print $1; exit }' /proc/net/arp)
	if [ -z "$ip" ] && con_enlace "$1"; then # sin tráfico con él, el KVM no lo ve: se le llama
		kill -USR1 "$(cat /tmp/udhcpd.pid)" 2>/dev/null
		sleep 1
		for d in $($BB dumpleases -f /tmp/udhcpd.leases | awk 'NR > 1 { print $2 }'); do ping -c1 -W1 "$d" >/dev/null 2>&1; done
	fi
	[ "$ip" = "$VISTO" ] && return
	VISTO=$ip
	n=
	if [ -n "$ip" ] && kill -USR1 "$(cat /tmp/udhcpd.pid)" 2>/dev/null; then
		sleep 1
		n=$($BB dumpleases -f /tmp/udhcpd.leases | awk -v ip="$ip" '$2 == ip { print substr($0, 35, 20) }' | cut -d. -f1 | tr -cd 'A-Za-z0-9_-')
	fi
	if [ -n "$n" ]; then echo "$n" >$NOMBRE; else rm -f $NOMBRE; fi
}

# Una sola copia vigilando.
PIDF=/tmp/usbnet.pid
if [ -f $PIDF ] && kill -0 "$(cat $PIDF)" 2>/dev/null; then exit 0; fi
echo $$ >$PIDF
# El alias de una copia anterior del script.
iptables -t nat -S OUTPUT | sed -n 's/^-A \(.* 172.30.30.2\/32 .*DNAT.*\)/-D \1/p' | while read -r regla; do iptables -t nat $regla; done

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
