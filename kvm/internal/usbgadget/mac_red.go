package usbgadget

import (
	"crypto/sha256"
	"net"
	"os"
	"regexp"
)

// MAC de la red USB: la del KVM (dev_addr) y la del equipo (host_addr).
//
// Salen del número de serie del procesador: distintas en cada KVM, para que en
// modo puente dos KVM no choquen en la misma red local, y siempre las mismas en
// uno dado, porque Linux nombra la tarjeta por su MAC (enx...) y el router
// reparte la IP por ella. No sirve el número de serie de la configuración: se
// puede cambiar desde la web, y la MAC no se puede cambiar con el USB en marcha.
var macRedKVM, macRedEquipo = macsRed(serieProcesador())

func serieProcesador() string {
	datos, err := os.ReadFile("/proc/cpuinfo")
	if err != nil {
		return ""
	}
	m := regexp.MustCompile(`(?m)^Serial\s*:\s*(\S+)`).FindSubmatch(datos)
	if m == nil {
		return ""
	}
	return string(m[1])
}

func macsRed(serie string) (kvm string, equipo string) {
	if serie == "" {
		return "02:4b:56:4d:00:01", "02:4b:56:4d:00:02"
	}
	h := sha256.Sum256([]byte("picokvm-red-usb:" + serie))
	// 02: administrada localmente. El último bit distingue los dos lados.
	mac := net.HardwareAddr{0x02, 0x4b, h[0], h[1], h[2], h[3] | 1}
	kvm = mac.String()
	mac[5] &^= 1
	return kvm, mac.String()
}
