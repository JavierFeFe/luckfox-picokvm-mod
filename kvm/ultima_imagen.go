package kvm

import (
	"os"
	"path/filepath"
	"time"
)

// LastVirtualMedia es la última imagen montada desde la web (KVM Storage o
// MicroSD), que se vuelve a montar al arrancar y tras cada reinicialización
// del USB. Se olvida al desmontarla desde la web, al montar algo que no se
// puede recuperar (por URL o desde el navegador) o si el fichero ya no existe.
type LastVirtualMedia struct {
	Source   string           `json:"source"` // "storage" o "sd"
	Filename string           `json:"filename"`
	Mode     VirtualMediaMode `json:"mode"`
}

const (
	lastMediaStorage = "storage"
	lastMediaSD      = "sd"
)

func rememberVirtualMedia(source, filename string, mode VirtualMediaMode) {
	last := &LastVirtualMedia{Source: source, Filename: filename, Mode: mode}
	if config.LastVirtualMedia != nil && *config.LastVirtualMedia == *last {
		return
	}
	config.LastVirtualMedia = last
	if err := SaveConfig(); err != nil {
		usbLogger.Warn().Err(err).Msg("failed to save last virtual media")
	}
}

func forgetVirtualMedia() {
	if config.LastVirtualMedia == nil {
		return
	}
	config.LastVirtualMedia = nil
	if err := SaveConfig(); err != nil {
		usbLogger.Warn().Err(err).Msg("failed to forget last virtual media")
	}
}

// Las órdenes de la web pasan por aquí (jsonrpc.go): solo ellas recuerdan u
// olvidan. Los desmontajes internos (reinicialización del USB, cambio de
// dispositivos USB, fin de una sesión con una imagen del navegador) llaman
// directamente a rpcUnmountImage y no borran el recuerdo.

func rpcMountWithStorageRemembered(filename string, mode VirtualMediaMode) error {
	err := rpcMountWithStorage(filename, mode)
	if err == nil {
		rememberVirtualMedia(lastMediaStorage, filename, mode)
	}
	return err
}

func rpcMountWithSDStorageRemembered(filename string, mode VirtualMediaMode) error {
	err := rpcMountWithSDStorage(filename, mode)
	if err == nil {
		rememberVirtualMedia(lastMediaSD, filename, mode)
	}
	return err
}

func rpcMountWithHTTPRemembered(url string, mode VirtualMediaMode) error {
	err := rpcMountWithHTTP(url, mode)
	if err == nil {
		forgetVirtualMedia()
	}
	return err
}

func rpcMountWithWebRTCRemembered(filename string, size int64, mode VirtualMediaMode) error {
	err := rpcMountWithWebRTC(filename, size, mode)
	if err == nil {
		forgetVirtualMedia()
	}
	return err
}

func rpcUnmountImageRemembered() error {
	err := rpcUnmountImage()
	forgetVirtualMedia()
	return err
}

// mountLastVirtualMedia vuelve a montar la imagen recordada, si existe.
// Reintenta unos segundos: tras arrancar o reinicializar, el disco virtual del
// gadget puede tardar en estar listo.
func mountLastVirtualMedia() {
	last := config.LastVirtualMedia
	if last == nil {
		return
	}
	folder := imagesFolder
	if last.Source == lastMediaSD {
		folder = SDImagesFolder
	}
	if _, err := os.Stat(filepath.Join(folder, last.Filename)); err != nil {
		usbLogger.Warn().Str("filename", last.Filename).Msg("last virtual media no longer exists, forgetting it")
		forgetVirtualMedia()
		return
	}
	var err error
	for i := 0; i < 5; i++ {
		if state, _ := rpcGetVirtualMediaState(); state != nil {
			return // ya hay algo montado
		}
		if last.Source == lastMediaSD {
			err = rpcMountWithSDStorage(last.Filename, last.Mode)
		} else {
			err = rpcMountWithStorage(last.Filename, last.Mode)
		}
		if err == nil {
			usbLogger.Info().Str("filename", last.Filename).Str("mode", string(last.Mode)).Msg("last virtual media mounted again")
			return
		}
		time.Sleep(time.Second)
	}
	usbLogger.Warn().Err(err).Str("filename", last.Filename).Msg("failed to mount last virtual media")
}
