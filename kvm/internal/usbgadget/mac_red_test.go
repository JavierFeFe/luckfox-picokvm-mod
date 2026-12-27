package usbgadget

import "testing"

func TestMacsRed(t *testing.T) {
	k1, e1 := macsRed("5542000000000001")
	k2, e2 := macsRed("5542000000000002")
	if k, e := macsRed("5542000000000001"); k != k1 || e != e1 {
		t.Fatal("con la misma serie tienen que salir las mismas MAC")
	}
	vistas := map[string]bool{k1: true, e1: true, k2: true, e2: true}
	if len(vistas) != 4 {
		t.Fatalf("MAC repetidas: %v", vistas)
	}
	if k, e := macsRed(""); k == e {
		t.Fatal("sin serie, los dos lados tienen la misma MAC")
	}
}
