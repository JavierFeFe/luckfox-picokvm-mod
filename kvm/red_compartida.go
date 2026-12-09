package kvm

import (
	"errors"
	"net"
	"os"
)

// Red compartida por USB con el equipo conectado: la tarjeta NCM la crea el
// gadget (usb_devices.network) y /userdata/usbnet.sh pone IP, DHCP y NAT.
// Mientras existe sharedNetworkOffFlag está desactivada a mano: usbnet.sh
// corta lo que sale del equipo (iptables). La misma marca la usan la casilla
// «RED» de la pantalla (kvm_display) y la barra de la web, así que los tres
// van a la par.
const sharedNetworkOffFlag = "/userdata/lan-virtual.off"

type SharedNetworkState struct {
	// Enabled: activada (no se ha desactivado a mano).
	Enabled bool `json:"enabled"`
	// Working: activada, con enlace USB con el equipo (usb0) y cable en el
	// KVM (eth0).
	Working bool `json:"working"`
}

func interfaceLinked(name string) bool {
	iface, err := net.InterfaceByName(name)
	if err != nil {
		return false
	}
	return iface.Flags&net.FlagUp != 0 && iface.Flags&net.FlagRunning != 0
}

func rpcGetSharedNetwork() (SharedNetworkState, error) {
	_, err := os.Stat(sharedNetworkOffFlag)
	enabled := errors.Is(err, os.ErrNotExist)
	return SharedNetworkState{
		Enabled: enabled,
		Working: enabled && interfaceLinked("usb0") && interfaceLinked("eth0"),
	}, nil
}

func rpcSetSharedNetwork(enabled bool) error {
	if enabled {
		if err := os.Remove(sharedNetworkOffFlag); err != nil && !errors.Is(err, os.ErrNotExist) {
			return err
		}
		return nil
	}
	f, err := os.Create(sharedNetworkOffFlag)
	if err != nil {
		return err
	}
	return f.Close()
}
