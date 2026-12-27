package kvm

import "testing"

func TestEsFotogramaCompleto(t *testing.T) {
	casos := []struct {
		nombre string
		data   []byte
		hevc   bool
		quiere bool
	}{
		{"h264 SPS+PPS+IDR", []byte{0, 0, 0, 1, 0x67, 9, 0, 0, 0, 1, 0x68, 9, 0, 0, 1, 0x65, 9}, false, true},
		{"h264 diferencia", []byte{0, 0, 0, 1, 0x41, 9, 9}, false, false},
		{"h264 solo SPS", []byte{0, 0, 0, 1, 0x67, 9}, false, false},
		{"hevc VPS+IDR_W_RADL", []byte{0, 0, 0, 1, 0x40, 1, 0, 0, 1, 0x26, 1}, true, true},
		{"hevc TRAIL_R", []byte{0, 0, 0, 1, 0x02, 1, 9}, true, false},
		{"vacío", nil, false, false},
	}
	for _, c := range casos {
		if got := esFotogramaCompleto(c.data, c.hevc); got != c.quiere {
			t.Errorf("%s: %v", c.nombre, got)
		}
	}
}
