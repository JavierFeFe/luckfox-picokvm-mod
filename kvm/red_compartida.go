package kvm

import (
	"errors"
	"fmt"
	"net"
	"os"
)

// Red compartida por USB con el equipo conectado: la tarjeta NCM la crea el
// gadget (usb_devices.network) y /userdata/usbnet.sh pone la red encima.
// Mientras existe sharedNetworkOffFlag está desactivada a mano: usbnet.sh
// corta lo que sale del equipo (iptables). La misma marca la usan la casilla
// «NET» de la pantalla (kvm_display) y la barra de la web, así que los tres
// van a la par.
const sharedNetworkOffFlag = "/userdata/lan-virtual.off"

// Con sharedNetworkNatFlag el equipo queda detrás del KVM (172.30.30.x); sin
// ella, en modo puente, la IP se la da el router. sharedNetworkAutoFlag: el
// router no se la da y usbnet.sh ha pasado solo a NAT. sharedNetworkChangeFlag:
// está cambiando de modo, con el enlace USB cortado unos segundos.
const (
	sharedNetworkNatFlag    = "/userdata/lan-nat.on"
	sharedNetworkAutoFlag   = "/tmp/usbnet.auto"
	sharedNetworkChangeFlag = "/tmp/usbnet.cambio"
)

type SharedNetworkState struct {
	// Mode: "bridge", "nat" u "off" (desactivada a mano).
	Mode string `json:"mode"`
	// Automatic: en NAT porque el router no da IP, no porque se haya elegido.
	Automatic bool `json:"automatic"`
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

func fileExists(path string) bool {
	_, err := os.Stat(path)
	return err == nil
}

func rpcGetSharedNetwork() (SharedNetworkState, error) {
	s := SharedNetworkState{Mode: "bridge"}
	switch {
	case fileExists(sharedNetworkOffFlag):
		return SharedNetworkState{Mode: "off"}, nil
	case fileExists(sharedNetworkNatFlag):
		s.Mode = "nat"
	case fileExists(sharedNetworkAutoFlag):
		s.Mode, s.Automatic = "nat", true
	}
	s.Working = (interfaceLinked("usb0") || fileExists(sharedNetworkChangeFlag)) && interfaceLinked("eth0")
	return s, nil
}

// Elegir puente estando en NAT automático es volver a probarlo.
func rpcSetSharedNetworkMode(mode string) error {
	switch mode {
	case "off":
		return createFlag(sharedNetworkOffFlag)
	case "nat":
		if err := createFlag(sharedNetworkNatFlag); err != nil {
			return err
		}
	case "bridge":
		if err := removeFlags(sharedNetworkNatFlag, sharedNetworkAutoFlag); err != nil {
			return err
		}
	default:
		return fmt.Errorf("unknown shared network mode: %q", mode)
	}
	return removeFlags(sharedNetworkOffFlag)
}

func createFlag(path string) error {
	f, err := os.Create(path)
	if err != nil {
		return err
	}
	return f.Close()
}

func removeFlags(paths ...string) error {
	for _, p := range paths {
		if err := os.Remove(p); err != nil && !errors.Is(err, os.ErrNotExist) {
			return err
		}
	}
	return nil
}
