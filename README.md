# luckfox-picokvm-mod

Modificaciones no oficiales del software del **Luckfox PicoKVM**: red compartida por USB (el equipo conectado, como uno más de la red local o detrás del KVM), última imagen recordada y una pantalla con la IP en grande y un selector de ISO.

*Unofficial modifications to the Luckfox PicoKVM software: USB network sharing (LAN-bridged or NAT), remembered virtual media and a reworked touch screen with an ISO picker. Documentation in Spanish.*

No es un firmware completo: es la app web (`kvm_app`), el programa de la pantalla (`kvm_display`) y los scripts que los acompañan, para instalarlos sobre el firmware oficial (probado con el sistema 0.1.6 y la app 0.1.2). No tiene relación con Luckfox ni con JetKVM, y se usa bajo tu responsabilidad.

## Qué añade

**App web (`kvm/`)**, sobre [luckfox-eng29/kvm](https://github.com/luckfox-eng29/kvm) `d5bfaff`:

- Una tarjeta de red USB (NCM) como un dispositivo más de la app (`usb_devices.network`), con direcciones MAC sacadas del número de serie del procesador: distintas en cada KVM y siempre las mismas en uno dado. La app la recrea cada vez que rehace el USB.
- Espera 3 s antes de reinicializar el USB cuando no encuentra el teclado o el ratón; antes desmontaba la imagen recién montada.
- Recuerda la última imagen montada, desde la web o desde la pantalla, y la vuelve a montar al arrancar.
- Botón «Shared Network» en la barra inferior, para elegir cómo sale a la red el equipo conectado: Bridge, NAT o Disabled.
- Lista, monta y expulsa las imágenes para la pantalla (`imagenes.go`), por un socket al que solo accede root.

**Pantalla (`kvm_display/`)**, sobre [luckfox-eng29/kvm_display](https://github.com/luckfox-eng29/kvm_display) `c9fdae1`:

- La IP en grande, dos indicadores finos (HDMI y USB) y dos botones grandes para el dedo: NET e ISO. Un toque en NET activa o corta la red compartida; una pulsación larga cambia entre puente (verde) y NAT (violeta).
- Selector de ISO: un toque en ISO deja elegir entre la memoria interna y la microSD y abre la lista de sus imágenes, para montarlas o expulsarlas; ver [Selector de ISO](#selector-de-iso).
- Debajo de la IP del KVM, el nombre y la IP del equipo conectado, mientras la red compartida funciona. El nombre es el que da el equipo al pedir la IP (opción 12 de DHCP); si no lo da, sale «Computer». Mientras no tiene IP, o la está cambiando, pone «Getting IP...».
- Táctil calibrado: el sensor estiraba la X y los toques en las casillas de los lados caían fuera.

**Modo puente (`puente/`)**: el equipo conectado recibe la IP del router y se ve desde toda la red local. Es el modo por defecto desde la `red9`; ver [Puente o NAT](#puente-o-nat).

El primer commit de cada carpeta es la copia original sin cambios; los siguientes son las modificaciones.

## Scripts

| Fichero | Va en | Qué hace |
|---|---|---|
| `scripts/usbnet.sh` | `/userdata/usbnet.sh` | Red compartida: aplica el modo elegido (puente o NAT) y pasa a NAT si el router no da IP. En NAT, traducción hacia `eth0` y DHCP para el equipo conectado. Los DNS que reparte están en el propio fichero |
| `puente/puente.c` (compilado) | `/userdata/bin/puente` | Modo puente: pasa el DHCP entre el equipo y el router, y apunta cómo se llama el equipo |
| `scripts/S99usbnet` | `/etc/init.d/S99usbnet` | Lanza `usbnet.sh` al arrancar |
| `scripts/S20zpantalla` | `/etc/init.d/S20zpantalla` | Pone la pantalla modificada en cada arranque, solo si la del firmware es la original conocida |
| `scripts/montar-iso.sh` | `/userdata/montar-iso.sh` | Monta o expulsa una imagen desde SSH |
| `scripts/captura.sh` | `/userdata/captura.sh` | Foto de la pantalla del equipo, en PNG: `ssh root@IP_DEL_KVM /userdata/captura.sh > pantalla.png`. No necesita la web ni corta a quien la esté viendo (necesita la app `red7`). Probada con H.264; con H.265, sin probar |
| `scripts/raton.sh` | `/userdata/raton.sh` | Mueve el ratón del equipo y pulsa, en los píxeles de la foto: `raton.sh clic 960 540`. También doble clic, botón derecho, arrastrar y rueda |
| `scripts/teclear.sh` | `/userdata/teclear.sh` | Teclea en el equipo conectado, con distribución española |
| `scripts/teclear-us.sh` | `/userdata/teclear-us.sh` | Lo mismo con distribución estadounidense, para la BIOS y GRUB |

`usbnet.sh` necesita además un busybox con `udhcpd`, que el del firmware no trae: el `busybox-static` armhf de Debian, en `/userdata/bin/busybox-debian`.

## Compilar

**App** (Go 1.24.3 y Node.js con npm):

```bash
cd kvm/ui && npm ci && npm run build:device
cd .. && GOTOOLCHAIN=local make build_dev VERSION_DEV=0.1.2+red10
```

Sale en `kvm/bin/kvm_app`.

**Pantalla** (zig 0.13.0):

```bash
cd kvm_display
make LUCKFOX_SDK_PATH=x CC="zig cc -target arm-linux-musleabihf -mcpu=cortex_a7 -O2 -fcommon" \
  LDFLAGS="-lpthread -lm -s -O2 -static"
```

Sale en `kvm_display/build/bin/kvm_display`. Si cambias una cabecera (`.h`), borra antes `kvm_display/build`: el Makefile no sabe qué ficheros la usan y mezclaría objetos viejos y nuevos.

**Modo puente** (zig 0.13.0):

```bash
cd puente
zig cc -target arm-linux-musleabihf -mcpu=cortex_a7 -O2 -static -s puente.c -o puente
```

## Instalar

Los programas ya compilados están en [Releases](https://github.com/JavierFeFe/luckfox-picokvm-mod/releases), con sus huellas SHA-256. Si los descargas, en las órdenes de abajo usa esos ficheros en lugar de `kvm/bin/kvm_app`, `kvm_display/build/bin/kvm_display` y `puente/puente`.

Con SSH activado en el KVM. Cambia `IP_DEL_KVM` por la suya y **guarda antes los originales**:

```bash
ssh root@IP_DEL_KVM 'cd /userdata/picokvm && cp -p bin/kvm_app kvm_app.orig && cp -p /usr/bin/kvm_display kvm_display.orig && md5sum /usr/bin/kvm_display | cut -d" " -f1 > kvm_display-orig.md5 && mkdir -p /userdata/bin'
scp kvm/bin/kvm_app root@IP_DEL_KVM:/userdata/picokvm/bin/kvm_app.nuevo
scp kvm_display/build/bin/kvm_display root@IP_DEL_KVM:/userdata/picokvm/kvm_display-red
scp puente/puente root@IP_DEL_KVM:/userdata/bin/
scp scripts/*.sh root@IP_DEL_KVM:/userdata/
scp scripts/S* root@IP_DEL_KVM:/etc/init.d/
ssh root@IP_DEL_KVM 'chmod 755 /userdata/*.sh /userdata/bin/puente /etc/init.d/S20zpantalla /etc/init.d/S99usbnet /userdata/picokvm/bin/kvm_app.nuevo /userdata/picokvm/kvm_display-red && mv /userdata/picokvm/bin/kvm_app.nuevo /userdata/picokvm/bin/kvm_app && reboot'
```

El MTP tiene que estar desactivado (`"mtp": false` en `usb_devices`, en `/userdata/kvm_config.json`): el controlador USB no tiene sitio para las dos cosas.

**Volver atrás:** copiar `kvm_app.orig` encima de `bin/kvm_app`, borrar `S20zpantalla` y `S99usbnet` de `/etc/init.d` y reiniciar. Actualizar la app desde la web también la sustituye por la oficial, y actualizar el firmware borra los dos ficheros de `/etc/init.d`.

## Selector de ISO

- **Montar**: toca ISO en la pantalla principal, elige «Internal memory» o «microSD card», desliza la lista y toca una imagen. Si ya había otra montada, la sustituye. **Expulsar**: toca la montada, que sale en azul. Siempre pide confirmación.
- La imagen montada se recuerda y se vuelve a montar al arrancar el KVM. Al expulsarla, se olvida.
- Las `.iso` se montan como CD y las `.img` como disco de solo lectura. Las imágenes se suben desde la web o se copian a `/userdata/picokvm/share`.
- **«Locked by the computer»**: Linux bloquea el CD en cuanto lo ve, aunque no lo use, y entonces no se puede expulsar. «Force» corta el USB un instante, como desenchufarlo: el teclado, el ratón y la red compartida se paran unos segundos.
- **Probado** con imágenes de la memoria interna y un equipo con Debian. Sin probar con una microSD.

## Puente o NAT

| | Puente (por defecto) | NAT |
|---|---|---|
| Color | Verde | Violeta |
| IP del equipo conectado | La da el router | 172.30.30.x, la da el KVM |
| Se llega a él desde la red local | Sí | No: sale a la red por la IP del KVM |

- **Cambiar de modo**: con «Shared Network» en la web o con una pulsación larga en NET. El KVM corta la red unos segundos para que el equipo pida otra IP, que sale en la pantalla. Lo elegido se conserva al reiniciar el KVM (`/userdata/lan-nat.on` existe si se ha elegido NAT).
- **Paso automático a NAT**: si el equipo pide IP y el router no se la ofrece en unos 15 segundos, el KVM pasa solo a NAT. Vuelve a probar el puente cuando el equipo se reconecta o se reinicia, al reiniciar el KVM o al elegir «Bridge»; mientras el equipo está en uso no, porque le cortaría la red. Un equipo con IP fija no pide nada, así que no lo activa.
- **Al actualizar desde la `red8` o anterior**, el KVM pasa a modo puente. La marca antigua, `/userdata/lan-puente.on`, ya no se usa.
- **Cómo funciona el puente**: el kernel del KVM no trae puentes de red, así que el KVM contesta por el equipo (proxy ARP) y `puente` pasa el DHCP al router. `/userdata/bin/puente --probar` pregunta al router qué IP daría, sin reservarla.
- **Límites del puente**: solo IPv4, y no pasa la difusión (mDNS, descubrimiento de equipos, Wake-on-LAN hacia el equipo).
- **En modo puente el equipo queda visible para toda la red local**: ponle contraseña a la web del KVM y cortafuegos al equipo. Si no lo quieres, elige NAT.
- **Probado** con un equipo con Debian y un router doméstico. Sin probar con Windows.

## Trampas conocidas

- **La web dice que ha expulsado la imagen y sigue puesta**: pasa cuando el equipo la tiene bloqueada. La casilla ISO de la pantalla enseña lo que hay de verdad y permite forzarlo.
- **La red USB se cae cuando Linux consulta el CD virtual vacío** (corregido en `red6`). Con `stall=1` en `mass_storage`, el KVM deja a veces de contestar y el equipo conectado reinicia el dispositivo USB entero; con `stall=0` no pasa. Con una versión anterior se evita en el equipo con `options usb-storage quirks=1d6b:0104:i` en `/etc/modprobe.d/` y `update-initramfs -u`; la BIOS sigue pudiendo arrancar desde una imagen del KVM.
- **No reiniciar `sshd` desde una sesión SSH**: la parada corta la conexión y el arranque no llega.
- **Casillas HDMI y USB en gris** tras relanzar la pantalla a mano: se arregla abriendo la web o reiniciando.

## Licencia

GPL v2 (ver [LICENSE](LICENSE)), la misma que los proyectos originales. La app deriva de [JetKVM](https://github.com/jetkvm/kvm) a través de la adaptación de Luckfox; los derechos del código original son de sus autores. Las modificaciones son de diciembre de 2026.
