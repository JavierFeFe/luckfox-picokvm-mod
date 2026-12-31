package kvm

import (
	"bufio"
	"errors"
	"fmt"
	"net"
	"os"
	"path"
	"path/filepath"
	"sort"
	"strings"
	"sync"
	"time"
)

// Selector de imágenes de la pantalla (kvm_display, iso.c). Va por un socket
// solo para root, como la captura (captura.go): una petición de una línea por
// conexión, con los campos separados por tabuladores.
//
//	list                    todas las imágenes: memoria interna y microSD
//	mount <carpeta> <name>  monta una; expulsa antes la que hubiera
//	eject                   expulsa la montada
//
// Con «force» al final de «mount» o de «eject», expulsa también la que el
// equipo tiene bloqueada (expulsarImagen).
//
// Responde con líneas y cierra. A «list»: «sd <estado>», una «image <carpeta>
// <montada 0|1> <bytes> <nombre>» por imagen y «ok». A las demás, «ok» o «error
// <código>». La carpeta es "storage" (memoria interna) o "sd".
//
// Monta y expulsa con las mismas funciones que la web, así que lo elegido aquí
// también se recuerda para el próximo arranque (ultima_imagen.go).
const imagenesSocket = "/var/run/kvm_imagenes.sock"

const maxImagenes = 100

var imagenesLock sync.Mutex

var (
	errImagenEnUso    = errors.New("in_use")
	errImagenNoEsta   = errors.New("gone")
	errImagenPeticion = errors.New("bad_request")
)

type imagen struct {
	Carpeta string
	Montada bool
	Bytes   int64
	Nombre  string
}

func startImagenesServer() {
	_ = os.Remove(imagenesSocket)
	listener, err := net.Listen("unix", imagenesSocket)
	if err != nil {
		usbLogger.Warn().Err(err).Msg("imagenes: no se pudo abrir el socket")
		return
	}
	if err := os.Chmod(imagenesSocket, 0600); err != nil {
		usbLogger.Warn().Err(err).Msg("imagenes: no se pudo proteger el socket")
		_ = listener.Close()
		return
	}
	go func() {
		for {
			conn, err := listener.Accept()
			if err != nil {
				usbLogger.Warn().Err(err).Msg("imagenes: error al aceptar")
				time.Sleep(time.Second)
				continue
			}
			go atenderImagenes(conn)
		}
	}()
}

func atenderImagenes(conn net.Conn) {
	defer conn.Close()
	_ = conn.SetReadDeadline(time.Now().Add(5 * time.Second))
	linea, err := bufio.NewReaderSize(conn, 1024).ReadString('\n')
	if err != nil {
		return
	}
	imagenesLock.Lock()
	respuesta, err := responderImagenes(strings.Split(strings.TrimSuffix(linea, "\n"), "\t"))
	imagenesLock.Unlock()
	if err != nil {
		usbLogger.Warn().Err(err).Str("peticion", strings.TrimSpace(linea)).Msg("imagenes: petición fallida")
		respuesta = "error\t" + codigoDeImagen(err) + "\n"
	}
	_ = conn.SetWriteDeadline(time.Now().Add(5 * time.Second))
	_, _ = conn.Write([]byte(respuesta))
}

func codigoDeImagen(err error) string {
	for _, conocido := range []error{errImagenEnUso, errImagenNoEsta, errImagenPeticion} {
		if errors.Is(err, conocido) {
			return conocido.Error()
		}
	}
	return "failed"
}

func responderImagenes(campos []string) (string, error) {
	if gadget == nil {
		return "", errors.New("el USB aún no está listo")
	}
	forzar := len(campos) > 1 && campos[0] != "list" && campos[len(campos)-1] == "force"
	if forzar {
		campos = campos[:len(campos)-1]
	}
	switch {
	case campos[0] == "list" && len(campos) == 1:
		return listarImagenes()
	case campos[0] == "mount" && len(campos) == 3:
		return "ok\n", montarImagen(campos[1], campos[2], forzar)
	case campos[0] == "eject" && len(campos) == 1:
		return "ok\n", expulsarImagen(forzar)
	}
	return "", errImagenPeticion
}

func rutaDeCarpeta(carpeta string) (string, error) {
	switch carpeta {
	case lastMediaStorage:
		return imagesFolder, nil
	case lastMediaSD:
		return SDImagesFolder, nil
	}
	return "", errImagenPeticion
}

func listarImagenes() (string, error) {
	montada, err := getMassStorageImage()
	if err != nil {
		return "", err
	}
	imagenes, err := imagenesDe(lastMediaStorage, imagesFolder, montada)
	if err != nil {
		return "", err
	}
	// Lo que se montó desde el navegador o por URL no está en ninguna carpeta:
	// sale lo primero, para poder expulsarlo.
	if strings.HasPrefix(montada, "/dev/") {
		web := imagen{Carpeta: lastMediaStorage, Montada: true, Nombre: "Mounted from the web"}
		if estado, _ := rpcGetVirtualMediaState(); estado != nil {
			web.Bytes = estado.Size
			if estado.Filename != "" {
				web.Nombre = estado.Filename
			} else if nombre := path.Base(estado.URL); nombre != "." && nombre != "/" {
				web.Nombre = nombre
			}
		}
		imagenes = append([]imagen{web}, imagenes...)
	}

	// Además de mirar, monta la tarjeta si está puesta y aún no lo está.
	estado, err := rpcGetSDMountStatus()
	if err != nil {
		usbLogger.Warn().Err(err).Msg("imagenes: la microSD no se puede leer")
	}
	sd := estado.Status
	if sd == SDMountOK {
		deLaTarjeta, err := imagenesDe(lastMediaSD, SDImagesFolder, montada)
		if err != nil {
			usbLogger.Warn().Err(err).Msg("imagenes: la microSD no se puede leer")
			sd = SDMountFail
		}
		imagenes = append(imagenes, deLaTarjeta...)
	}
	return textoDeLista(string(sd), imagenes), nil
}

// imagenesDe lee las imágenes de una carpeta, por orden alfabético. Una subida
// a medias acaba en «.incomplete» y no sale. system_info.img es de Luckfox, no
// una imagen que se elija: solo sale si es la montada.
func imagenesDe(carpeta, ruta, montada string) ([]imagen, error) {
	ficheros, err := os.ReadDir(ruta)
	if err != nil {
		return nil, err
	}
	var imagenes []imagen
	for _, f := range ficheros {
		esta := filepath.Join(ruta, f.Name()) == montada
		if f.IsDir() || !esta && (!esImagen(f.Name()) || f.Name() == "system_info.img") {
			continue
		}
		info, err := f.Info()
		if err != nil {
			continue // se ha borrado mientras se leía la carpeta
		}
		imagenes = append(imagenes, imagen{Carpeta: carpeta, Montada: esta, Bytes: info.Size(), Nombre: f.Name()})
	}
	sort.SliceStable(imagenes, func(i, j int) bool {
		return strings.ToLower(imagenes[i].Nombre) < strings.ToLower(imagenes[j].Nombre)
	})
	if len(imagenes) > maxImagenes {
		imagenes = imagenes[:maxImagenes]
	}
	return imagenes, nil
}

// Los nombres con «._» son restos de macOS en las tarjetas, no imágenes.
func esImagen(nombre string) bool {
	switch strings.ToLower(filepath.Ext(nombre)) {
	case ".iso", ".img":
		return !strings.HasPrefix(nombre, "._")
	}
	return false
}

func textoDeLista(sd string, imagenes []imagen) string {
	var b strings.Builder
	fmt.Fprintf(&b, "sd\t%s\n", sd)
	for _, i := range imagenes {
		// Un nombre con saltos de línea o tabuladores rompería la respuesta.
		if strings.ContainsAny(i.Nombre, "\t\n") {
			continue
		}
		montada := 0
		if i.Montada {
			montada = 1
		}
		fmt.Fprintf(&b, "image\t%s\t%d\t%d\t%s\n", i.Carpeta, montada, i.Bytes, i.Nombre)
	}
	b.WriteString("ok\n")
	return b.String()
}

// modoDeImagen: las .iso, como CD; las .img, como disco (de solo lectura).
func modoDeImagen(nombre string) VirtualMediaMode {
	if strings.EqualFold(filepath.Ext(nombre), ".img") {
		return Disk
	}
	return CDROM
}

func montarImagen(carpeta, nombre string, forzar bool) error {
	ruta, err := rutaDeCarpeta(carpeta)
	if err != nil {
		return err
	}
	nombre, err = sanitizeFilename(nombre)
	if err != nil || !esImagen(nombre) {
		return errImagenPeticion
	}
	completa := filepath.Join(ruta, nombre)
	// Antes de expulsar la que haya: si esta ya no existe, no se toca nada.
	if _, err := os.Stat(completa); err != nil {
		return fmt.Errorf("%w: %w", errImagenNoEsta, err)
	}
	if montada, err := getMassStorageImage(); err == nil && montada == completa {
		return nil
	}
	if err := expulsarImagen(forzar); err != nil {
		return err
	}
	if carpeta == lastMediaSD {
		return rpcMountWithSDStorageRemembered(nombre, modoDeImagen(nombre))
	}
	return rpcMountWithStorageRemembered(nombre, modoDeImagen(nombre))
}

// expulsarImagen comprueba primero que el equipo la suelta: rpcUnmountImage da
// por expulsada también la que sigue puesta porque el equipo la tiene bloqueada.
// Linux bloquea la bandeja en cuanto ve el CD, aunque no lo use, y solo la suelta
// al expulsarlo él. Con forzar se corta el USB un instante, que es como
// desenchufarlo: el bloqueo se pierde, y también el teclado, el ratón y la red
// compartida durante unos segundos.
func expulsarImagen(forzar bool) error {
	montada, err := getMassStorageImage()
	if err != nil {
		return err
	}
	if montada != "" {
		err := setMassStorageImage("\n")
		if err != nil && forzar {
			err = expulsarSinUSB()
		}
		if err != nil {
			return fmt.Errorf("%w: %w", errImagenEnUso, err)
		}
	}
	return rpcUnmountImageRemembered()
}

func expulsarSinUSB() error {
	usbLogger.Info().Msg("imagenes: se corta el USB para soltar la imagen bloqueada")
	if err := gadget.UnbindUDC(); err != nil {
		return err
	}
	time.Sleep(300 * time.Millisecond)
	err := setMassStorageImage("\n")
	// Pase lo que pase con la imagen, el USB se vuelve a conectar.
	if errUSB := gadget.BindUDC(); errUSB != nil {
		return errUSB
	}
	if errTeclado := gadget.OpenKeyboardHidFile(); errTeclado != nil {
		usbLogger.Warn().Err(errTeclado).Msg("imagenes: no se pudo reabrir el teclado")
	}
	return err
}
