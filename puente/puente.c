/*
 * puente: el equipo conectado al PicoKVM por USB, como uno más de la red local.
 *
 * El kernel del KVM no trae el puente de red (CONFIG_BRIDGE), así que se hace
 * con proxy ARP: el KVM contesta por la IP del equipo en eth0 y le reenvía lo
 * que llega. Este programa pone lo que falta:
 *   - pasa el DHCP entre usb0 y eth0, para que la IP la dé el router;
 *   - mantiene la ruta de esa IP hacia usb0 y la escribe en FICHERO_IP, de
 *     donde la leen la pantalla y usbnet.sh;
 *   - apunta en FICHERO_NOMBRE cómo se llama el equipo (lo dice al pedir la IP),
 *     para la pantalla;
 *   - si el router no contesta a las peticiones del equipo, crea FICHERO_AUTO y
 *     usbnet.sh pasa al otro modo (NAT), que le da la IP desde el KVM.
 * proxy_arp e ip_forward los activa usbnet.sh.
 *
 * Al router se le pide con la marca de difusión y sin declararse relay
 * (giaddr): así contesta también un router doméstico, que suele ignorar a los
 * relays.
 *
 *   puente            se queda en marcha
 *   puente --probar   pregunta al router qué IP daría, sin reservarla
 */
#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <net/if_arp.h>
#include <net/route.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define LAN "eth0"
#define USB "usb0"
#define FICHERO_IP "/tmp/puente.ip"
#define FICHERO_NOMBRE "/tmp/equipo.nombre"
#define FICHERO_AUTO "/tmp/usbnet.auto"
/* Tantas peticiones sin oferta del router durante tantos segundos. Un equipo pide
 * a los 0, 4 y 12 s, y el instalador de Debian se rinde a los 25. */
#define PETICIONES 3
#define SEGUNDOS 15

/* Cabecera BOOTP: posiciones y tamaños (RFC 2131). */
enum { OP = 0, HLEN = 2, XID = 4, FLAGS = 10, YIADDR = 16, CHADDR = 28, COOKIE = 236, OPCIONES = 240 };
enum { DISCOVER = 1, OFFER = 2, ACK = 5 };

static int s_usb = -1, s_lan = -1, s_ctl = -1;
static unsigned idx_usb, idx_lan;
static in_addr_t ip_equipo; /* 0: no la hay */
static unsigned char mac_equipo[6];
static int peticiones; /* sin respuesta desde pide_desde */
static time_t pide_desde;
static volatile sig_atomic_t salir;

static void al_salir(int n) { (void)n; salir = 1; }

/* Sin la hora del reloj, que salta al ponerse en hora tras arrancar. */
static time_t segundos(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec;
}

static int abrir(const char *dev, int puerto)
{
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), si = 1;
    if (s < 0)
        return -1;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(puerto)};
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &si, sizeof si);
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &si, sizeof si);
    if (setsockopt(s, SOL_SOCKET, SO_BINDTODEVICE, dev, strlen(dev) + 1) || bind(s, (void *)&a, sizeof a)) {
        close(s);
        return -1;
    }
    return s;
}

static void difundir(int s, int puerto, const unsigned char *p, size_t n)
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(puerto), .sin_addr.s_addr = INADDR_BROADCAST};
    if (s >= 0)
        sendto(s, p, n, 0, (void *)&a, sizeof a);
}

/* Datos de una opción DHCP y su tamaño en `tam`; NULL si no la trae o no cabe. */
static const unsigned char *opcion(const unsigned char *p, size_t n, int cual, size_t *tam)
{
    static const unsigned char magia[4] = {99, 130, 83, 99};
    if (n < OPCIONES || memcmp(p + COOKIE, magia, 4))
        return NULL;
    for (size_t i = OPCIONES; i + 1 < n && p[i] != 255;) {
        if (p[i] == 0) {
            i++;
            continue;
        }
        if (p[i] == cual && p[i + 1] && i + 2 + p[i + 1] <= n) {
            *tam = p[i + 1];
            return p + i + 2;
        }
        i += 2 + p[i + 1];
    }
    return NULL;
}

/* Tipo de mensaje DHCP (opción 53); 0 si no es DHCP. */
static int tipo_dhcp(const unsigned char *p, size_t n)
{
    size_t t;
    const unsigned char *o = opcion(p, n, 53, &t);
    return o ? *o : 0;
}

static void escribir(const char *fichero, const char *texto)
{
    char tmp[64];
    snprintf(tmp, sizeof tmp, "%s.tmp", fichero);
    FILE *f = fopen(tmp, "w");
    if (f) {
        fprintf(f, "%s\n", texto);
        fclose(f);
        rename(tmp, fichero);
    }
}

/* El nombre del equipo (opción 12), sin el dominio. Lo escribe el equipo: solo
 * pasan letras sin acento, cifras, guiones y guiones bajos. Quien no lo dice
 * (la BIOS al arrancar por red) borra el anterior, que podría ser de otro. */
static void apuntar_nombre(const unsigned char *p, size_t n)
{
    char nombre[64];
    size_t t = 0, k = 0;
    const unsigned char *o = opcion(p, n, 12, &t);
    for (size_t i = 0; i < t && o[i] != '.' && k < sizeof nombre - 1; i++)
        if ((o[i] >= 'a' && o[i] <= 'z') || (o[i] >= 'A' && o[i] <= 'Z') || (o[i] >= '0' && o[i] <= '9') ||
            o[i] == '-' || o[i] == '_')
            nombre[k++] = o[i];
    nombre[k] = 0;
    if (k)
        escribir(FICHERO_NOMBRE, nombre);
    else
        unlink(FICHERO_NOMBRE);
}

static in_addr_t dato_if(const char *dev, unsigned long que)
{
    struct ifreq r = {0};
    strncpy(r.ifr_name, dev, IFNAMSIZ - 1);
    if (ioctl(s_ctl, que, &r))
        return 0;
    return ((struct sockaddr_in *)&r.ifr_addr)->sin_addr.s_addr;
}

static int con_enlace(const char *dev)
{
    struct ifreq r = {0};
    strncpy(r.ifr_name, dev, IFNAMSIZ - 1);
    return !ioctl(s_ctl, SIOCGIFFLAGS, &r) && (r.ifr_flags & IFF_RUNNING);
}

static in_addr_t salida(void) /* puerta de enlace de la LAN */
{
    FILE *f = fopen("/proc/net/route", "r");
    char l[200], dev[16];
    unsigned dst, gw;
    in_addr_t r = 0;
    while (f && !r && fgets(l, sizeof l, f))
        if (sscanf(l, "%15s %x %x", dev, &dst, &gw) == 3 && !dst && !strcmp(dev, LAN))
            r = gw;
    if (f)
        fclose(f);
    return r;
}

/* Solo una IP de la red local que no sea del KVM ni del router: con una de esas
 * se cortaría la red del KVM o la salida a internet. */
static int admisible(in_addr_t ip)
{
    in_addr_t mia = dato_if(LAN, SIOCGIFADDR), masc = dato_if(LAN, SIOCGIFNETMASK);
    return ip && mia && masc && (ip & masc) == (mia & masc) && ip != mia && ip != salida() && (ip | masc) != 0xffffffffu &&
           (ip & ~masc);
}

static int ruta(int orden, in_addr_t ip)
{
    struct rtentry r = {0};
    ((struct sockaddr_in *)&r.rt_dst)->sin_family = AF_INET;
    ((struct sockaddr_in *)&r.rt_dst)->sin_addr.s_addr = ip;
    r.rt_genmask.sa_family = AF_INET;
    ((struct sockaddr_in *)&r.rt_genmask)->sin_addr.s_addr = 0xffffffffu;
    r.rt_flags = RTF_UP | RTF_HOST;
    r.rt_dev = USB;
    return ioctl(s_ctl, orden, &r) && errno != EEXIST;
}

static void fijar(in_addr_t ip)
{
    if (ip == ip_equipo) {
        if (ip)
            ruta(SIOCADDRT, ip); /* se pierde al rehacerse usb0 */
        return;
    }
    if (ip_equipo)
        ruta(SIOCDELRT, ip_equipo);
    ip_equipo = ip;
    if (!ip) {
        unlink(FICHERO_IP);
        return;
    }
    ruta(SIOCADDRT, ip);
    escribir(FICHERO_IP, inet_ntoa((struct in_addr){ip}));
}

/* Un equipo que ya tenía su IP (o la lleva fija) no pide DHCP: se le conoce
 * porque pregunta por ARP. */
static in_addr_t vecino(void)
{
    FILE *f = fopen("/proc/net/arp", "r");
    char l[160], dir[16], dev[16];
    unsigned est;
    in_addr_t r = 0;
    while (f && !r && fgets(l, sizeof l, f))
        if (sscanf(l, "%15s %*s %x %*s %*s %15s", dir, &est, dev) == 3 && (est & ATF_COM) && !strcmp(dev, USB) &&
            admisible(inet_addr(dir)))
            r = inet_addr(dir);
    if (f)
        fclose(f);
    return r;
}

/* kvm_app rehace la tarjeta USB cuando quiere: el socket se queda atado a la
 * anterior y hay que abrirlo de nuevo. */
static void revisar(void)
{
    unsigned u = if_nametoindex(USB), l = if_nametoindex(LAN);
    if (u != idx_usb || s_usb < 0) {
        if (s_usb >= 0)
            close(s_usb);
        s_usb = u ? abrir(USB, 67) : -1;
        idx_usb = u;
    }
    if (l != idx_lan || s_lan < 0) {
        if (s_lan >= 0)
            close(s_lan);
        s_lan = l ? abrir(LAN, 68) : -1;
        idx_lan = l;
    }
    if (!u || !con_enlace(USB)) {
        fijar(0);
        unlink(FICHERO_NOMBRE); /* el siguiente puede ser otro equipo */
        peticiones = 0;
    } else
        fijar(ip_equipo && admisible(ip_equipo) ? ip_equipo : vecino());
}

static int probar(void)
{
    unsigned char p[300] = {1, 1, 6, 0}, r[1500];
    unsigned mac[6]; /* la del equipo, la que le pone kvm_app */
    FILE *g = fopen("/sys/kernel/config/usb_gadget/kvm/functions/ncm.usb0/host_addr", "r");
    if (!g || fscanf(g, "%x:%x:%x:%x:%x:%x", mac, mac + 1, mac + 2, mac + 3, mac + 4, mac + 5) != 6) {
        puts("no hay tarjeta de red USB");
        return 1;
    }
    fclose(g);
    static const unsigned char op[] = {99, 130, 83, 99, 53, 1, DISCOVER, 55, 3, 1, 3, 6, 255};
    unsigned xid = time(NULL) ^ getpid() << 16;
    memcpy(p + XID, &xid, 4);
    p[FLAGS] = 0x80;
    for (int i = 0; i < 6; i++)
        p[CHADDR + i] = mac[i];
    memcpy(p + COOKIE, op, sizeof op);
    int s = abrir(LAN, 68);
    if (s < 0) {
        perror(LAN);
        return 1;
    }
    for (int i = 0; i < 3; i++) {
        difundir(s, 67, p, sizeof p);
        struct pollfd f = {s, POLLIN, 0};
        time_t fin = time(NULL) + 4;
        while (time(NULL) < fin && poll(&f, 1, 1000) >= 0) {
            struct sockaddr_in de;
            socklen_t t = sizeof de;
            ssize_t n = f.revents ? recvfrom(s, r, sizeof r, MSG_DONTWAIT, (void *)&de, &t) : 0;
            if (n >= OPCIONES && r[OP] == 2 && !memcmp(r + XID, &xid, 4) && tipo_dhcp(r, n) == OFFER) {
                in_addr_t ip;
                memcpy(&ip, r + YIADDR, 4);
                printf("%s ofrece ", inet_ntoa(de.sin_addr));
                printf("%s\n", inet_ntoa((struct in_addr){ip}));
                return 0;
            }
        }
    }
    puts("el router no contesta");
    return 1;
}

int main(int argc, char **argv)
{
    s_ctl = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (argc > 1 && !strcmp(argv[1], "--probar"))
        return probar();
    signal(SIGTERM, al_salir);
    signal(SIGINT, al_salir);
    unsigned char p[1500];
    while (!salir) {
        revisar();
        if (peticiones >= PETICIONES && segundos() - pide_desde >= SEGUNDOS) {
            escribir(FICHERO_AUTO, "el router no da IP");
            peticiones = 0;
        }
        struct pollfd f[2] = {{s_usb, POLLIN, 0}, {s_lan, POLLIN, 0}};
        if (poll(f, 2, 1000) <= 0)
            continue;
        if (f[0].revents) { /* del equipo hacia el router */
            ssize_t n = recv(s_usb, p, sizeof p, MSG_DONTWAIT);
            if (n >= OPCIONES && p[OP] == 1 && p[HLEN] == 6 && tipo_dhcp(p, n)) {
                memcpy(mac_equipo, p + CHADDR, 6);
                apuntar_nombre(p, n);
                /* Solo DISCOVER: quien renueva una IP que ya tiene manda REQUEST. */
                if (tipo_dhcp(p, n) == DISCOVER && !peticiones++)
                    pide_desde = segundos();
                p[FLAGS] |= 0x80;
                difundir(s_lan, 67, p, n);
            } else if (n < 0 && errno != EAGAIN) {
                close(s_usb);
                s_usb = -1;
            }
        }
        if (f[1].revents) { /* del router hacia el equipo */
            ssize_t n = recv(s_lan, p, sizeof p, MSG_DONTWAIT);
            if (n >= OPCIONES && p[OP] == 2 && !memcmp(p + CHADDR, mac_equipo, 6)) {
                difundir(s_usb, 68, p, n);
                in_addr_t ip;
                memcpy(&ip, p + YIADDR, 4);
                int tipo = tipo_dhcp(p, n);
                if ((tipo == OFFER || tipo == ACK) && admisible(ip))
                    peticiones = 0; /* basta la oferta: la BIOS, al arrancar por red, no la acepta */
                if (tipo == ACK && admisible(ip))
                    fijar(ip);
            } else if (n < 0 && errno != EAGAIN) {
                close(s_lan);
                s_lan = -1;
            }
        }
    }
    fijar(0);
    return 0;
}
