package kvm

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"testing"

	"kvm/internal/usbgadget"
)

func TestImagenesDe(t *testing.T) {
	dir := t.TempDir()
	for _, n := range []string{"b.ISO", "a.iso", "disco.img", "system_info.img", "notas.txt", "x.iso.incomplete", "._a.iso"} {
		if err := os.WriteFile(filepath.Join(dir, n), []byte("abc"), 0600); err != nil {
			t.Fatal(err)
		}
	}
	if err := os.Mkdir(filepath.Join(dir, "carpeta.iso"), 0700); err != nil {
		t.Fatal(err)
	}
	comprobar := func(montada, quiero string) {
		t.Helper()
		imagenes, err := imagenesDe("storage", dir, montada)
		if err != nil {
			t.Fatal(err)
		}
		if tengo := textoDeLista("ok", imagenes); tengo != quiero {
			t.Errorf("tengo %q, quiero %q", tengo, quiero)
		}
	}
	cabecera := "sd\tok\n"
	comprobar("", cabecera+"image\tstorage\t0\t3\ta.iso\nimage\tstorage\t0\t3\tb.ISO\nimage\tstorage\t0\t3\tdisco.img\nok\n")
	comprobar(filepath.Join(dir, "system_info.img"),
		cabecera+"image\tstorage\t0\t3\ta.iso\nimage\tstorage\t0\t3\tb.ISO\nimage\tstorage\t0\t3\tdisco.img\nimage\tstorage\t1\t3\tsystem_info.img\nok\n")
	if _, err := imagenesDe("sd", filepath.Join(dir, "no"), ""); err == nil {
		t.Error("una carpeta que no existe tiene que dar error")
	}
}

func TestPeticionesDeImagenes(t *testing.T) {
	if _, err := responderImagenes([]string{"list"}); err == nil {
		t.Error("sin USB tiene que dar error")
	}
	gadget = &usbgadget.UsbGadget{}
	defer func() { gadget = nil }()
	for _, campos := range [][]string{{""}, {"mount", "storage"}, {"mount", "otra", "a.iso"},
		{"mount", "storage", "../../etc/passwd"}, {"mount", "storage", "notas.txt"}, {"eject", "x"}, {"force"}, {"list", "storage"}, {"list", "force"}} {
		if _, err := responderImagenes(campos); !errors.Is(err, errImagenPeticion) {
			t.Errorf("%q: %v", campos, err)
		}
	}
	if _, err := responderImagenes([]string{"mount", "storage", "no-existe.iso"}); codigoDeImagen(err) != "gone" {
		t.Errorf("imagen que no existe: %v", err)
	}
	if c := codigoDeImagen(fmt.Errorf("otro")); c != "failed" {
		t.Error(c)
	}
	if modoDeImagen("A.IMG") != Disk || modoDeImagen("a.iso") != CDROM {
		t.Error("modo equivocado")
	}
}
