package kvm

import (
	"net"
	"os"
	"time"
)

// Foto de la pantalla del equipo sin abrir la web (scripts/captura.sh). Quien
// se conecta a capturaSocket recibe un único fotograma completo, tal como sale
// del codificador (H.264 o H.265), y se cierra. Usa el mismo reparto que
// /video/stream, así que no echa a quien esté viendo la web.
// Va por un socket solo para root y no por HTTP: funciona igual con contraseña
// en la web y no abre nada a la red.
const capturaSocket = "/var/run/kvm_captura.sock"

// El codificador manda un fotograma completo cada 60 (uno por segundo).
const capturaEspera = 5 * time.Second

func startCapturaServer() {
	_ = os.Remove(capturaSocket)
	listener, err := net.Listen("unix", capturaSocket)
	if err != nil {
		videoLogger.Warn().Err(err).Msg("captura: no se pudo abrir el socket")
		return
	}
	if err := os.Chmod(capturaSocket, 0600); err != nil {
		videoLogger.Warn().Err(err).Msg("captura: no se pudo proteger el socket")
		_ = listener.Close()
		return
	}
	go func() {
		for {
			conn, err := listener.Accept()
			if err != nil {
				videoLogger.Warn().Err(err).Msg("captura: error al aceptar")
				time.Sleep(time.Second)
				continue
			}
			go enviarCaptura(conn)
		}
	}()
}

func enviarCaptura(conn net.Conn) {
	defer conn.Close()
	// Sin señal no hay fotogramas: se cierra sin mandar nada.
	if !lastVideoState.Ready {
		return
	}
	id, ch := videoBroadcaster.Subscribe()
	defer videoBroadcaster.Unsubscribe(id)
	limite := time.After(capturaEspera)
	for {
		select {
		case data, ok := <-ch:
			if !ok {
				return
			}
			if esFotogramaCompleto(data, streamEncodecType == "hevc") {
				_ = conn.SetWriteDeadline(time.Now().Add(capturaEspera))
				_, _ = conn.Write(data)
				return
			}
		case <-limite:
			return
		}
	}
}

// esFotogramaCompleto dice si el paquete lleva una imagen que se puede
// descodificar sola (IDR en H.264; IRAP, tipos 16 a 21, en H.265). Recorre las
// unidades NAL, que empiezan por 00 00 01, y para en la primera de imagen.
func esFotogramaCompleto(data []byte, hevc bool) bool {
	for i := 0; i+3 < len(data); i++ {
		if data[i] != 0 || data[i+1] != 0 || data[i+2] != 1 {
			continue
		}
		if hevc {
			if tipo := data[i+3] >> 1 & 0x3f; tipo < 32 {
				return tipo >= 16 && tipo <= 21
			}
		} else if tipo := data[i+3] & 0x1f; tipo >= 1 && tipo <= 5 {
			return tipo == 5
		}
		i += 2
	}
	return false
}
