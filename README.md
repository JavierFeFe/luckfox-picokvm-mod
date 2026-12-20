# luckfox-picokvm-mod

Modificaciones no oficiales del software del **Luckfox PicoKVM**: red compartida por USB, última imagen recordada y una pantalla principal con la IP en grande.

*Unofficial modifications to the Luckfox PicoKVM software: USB network sharing, remembered virtual media and a reworked main screen. Documentation in Spanish.*

No es un firmware completo: es la app web (`kvm_app`), el programa de la pantalla (`kvm_display`) y los scripts que los acompañan, para instalarlos sobre el firmware oficial (probado con el sistema 0.1.6 y la app 0.1.2). No tiene relación con Luckfox ni con JetKVM, y se usa bajo tu responsabilidad.

## Qué añade

**App web (`kvm/`)**, sobre [luckfox-eng29/kvm](https://github.com/luckfox-eng29/kvm) `d5bfaff`:

- Una tarjeta de red USB (NCM) como un dispositivo más de la app (`usb_devices.network`), con direcciones MAC fijas. La app la recrea cada vez que rehace el USB.
- Espera 3 s antes de reinicializar el USB cuando no encuentra el teclado o el ratón; antes desmontaba la imagen recién montada.
- Recuerda la última imagen montada desde la web y la vuelve a montar al arrancar.
- Botón «Shared Network» en la barra inferior.

**Pantalla (`kvm_display/`)**, sobre [luckfox-eng29/kvm_display](https://github.com/luckfox-eng29/kvm_display) `c9fdae1`:

- La IP en grande y tres casillas iguales: HDMI, USB y RED. Tocar RED activa o corta la red compartida.
- Táctil calibrado: el sensor estiraba la X y los toques en las casillas de los lados caían fuera.

El primer commit de cada carpeta es la copia original sin cambios; los siguientes son las modificaciones.

## Scripts

| Fichero | Va en | Qué hace |
|---|---|---|
| `scripts/usbnet.sh` | `/userdata/usbnet.sh` | Red compartida: IP 172.30.30.1, NAT hacia `eth0` y DHCP para el equipo conectado. Los DNS que reparte están en el propio fichero |
| `scripts/S99usbnet` | `/etc/init.d/S99usbnet` | Lanza `usbnet.sh` al arrancar |
| `scripts/S20zpantalla` | `/etc/init.d/S20zpantalla` | Pone la pantalla modificada en cada arranque, solo si la del firmware es la original conocida |
| `scripts/montar-iso.sh` | `/userdata/montar-iso.sh` | Monta o expulsa una imagen desde SSH |
| `scripts/teclear.sh` | `/userdata/teclear.sh` | Teclea en el equipo conectado, con distribución española |
| `scripts/teclear-us.sh` | `/userdata/teclear-us.sh` | Lo mismo con distribución estadounidense, para la BIOS y GRUB |

`usbnet.sh` necesita además un busybox con `udhcpd`, que el del firmware no trae: el `busybox-static` armhf de Debian, en `/userdata/bin/busybox-debian`.

## Compilar

**App** (Go 1.24.3 y Node.js con npm):

```bash
cd kvm/ui && npm ci && npm run build:device
cd .. && GOTOOLCHAIN=local make build_dev VERSION_DEV=0.1.2+red4
```

Sale en `kvm/bin/kvm_app`.

**Pantalla** (zig 0.13.0):

```bash
cd kvm_display
make LUCKFOX_SDK_PATH=x CC="zig cc -target arm-linux-musleabihf -mcpu=cortex_a7 -O2 -fcommon" \
  LDFLAGS="-lpthread -lm -s -O2 -static"
```

Sale en `kvm_display/build/bin/kvm_display`.

## Instalar

Los dos programas ya compilados están en [Releases](https://github.com/JavierFeFe/luckfox-picokvm-mod/releases), con sus huellas SHA-256. Si los descargas, en las órdenes de abajo usa esos ficheros en lugar de `kvm/bin/kvm_app` y `kvm_display/build/bin/kvm_display`.

Con SSH activado en el KVM. Cambia `IP_DEL_KVM` por la suya y **guarda antes los originales**:

```bash
ssh root@IP_DEL_KVM 'cd /userdata/picokvm && cp -p bin/kvm_app kvm_app.orig && cp -p /usr/bin/kvm_display kvm_display.orig && md5sum /usr/bin/kvm_display | cut -d" " -f1 > kvm_display-orig.md5 && mkdir -p /userdata/bin'
scp kvm/bin/kvm_app root@IP_DEL_KVM:/userdata/picokvm/bin/kvm_app.nuevo
scp kvm_display/build/bin/kvm_display root@IP_DEL_KVM:/userdata/picokvm/kvm_display-red
scp scripts/*.sh root@IP_DEL_KVM:/userdata/
scp scripts/S* root@IP_DEL_KVM:/etc/init.d/
ssh root@IP_DEL_KVM 'chmod 755 /userdata/*.sh /etc/init.d/S20zpantalla /etc/init.d/S99usbnet /userdata/picokvm/bin/kvm_app.nuevo /userdata/picokvm/kvm_display-red && mv /userdata/picokvm/bin/kvm_app.nuevo /userdata/picokvm/bin/kvm_app && reboot'
```

El MTP tiene que estar desactivado (`"mtp": false` en `usb_devices`, en `/userdata/kvm_config.json`): el controlador USB no tiene sitio para las dos cosas.

**Volver atrás:** copiar `kvm_app.orig` encima de `bin/kvm_app`, borrar `S20zpantalla` y `S99usbnet` de `/etc/init.d` y reiniciar. Actualizar la app desde la web también la sustituye por la oficial, y actualizar el firmware borra los dos ficheros de `/etc/init.d`.

## Trampas conocidas

- **La red USB se cae cuando Linux consulta el CD virtual vacío.** El equipo conectado reinicia el dispositivo USB entero. Se evita en ese equipo con `options usb-storage quirks=1d6b:0104:i` en `/etc/modprobe.d/` y `update-initramfs -u`; la BIOS sigue pudiendo arrancar desde una imagen del KVM.
- **No reiniciar `sshd` desde una sesión SSH**: la parada corta la conexión y el arranque no llega.
- **Casillas HDMI y USB en gris** tras relanzar la pantalla a mano: se arregla abriendo la web o reiniciando.

## Licencia

GPL v2 (ver [LICENSE](LICENSE)), la misma que los proyectos originales. La app deriva de [JetKVM](https://github.com/jetkvm/kvm) a través de la adaptación de Luckfox; los derechos del código original son de sus autores. Las modificaciones son de diciembre de 2026.
