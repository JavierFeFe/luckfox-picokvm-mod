package usbgadget

var massStorageBaseConfig = gadgetConfigItem{
	order:      3000,
	device:     "mass_storage.usb0",
	path:       []string{"functions", "mass_storage.usb0"},
	configPath: []string{"mass_storage.usb0"},
	attrs: gadgetAttributes{
		// Con "1", el controlador USB del KVM pierde a veces la respuesta al bloqueo
		// y el equipo reinicia el USB entero: se cae también la red compartida.
		"stall": "0",
	},
}

var massStorageLun0Config = gadgetConfigItem{
	order: 3001,
	path:  []string{"functions", "mass_storage.usb0", "lun.0"},
	attrs: gadgetAttributes{
		"cdrom":     "1",
		"ro":        "1",
		"removable": "1",
		"file":      "\n",
		// the additional whitespace is intentional to avoid the "KVM V irtual Media" string
		// Vendor (8 chars), product (16 chars)
		"inquiry_string": "KVM  Virtual Media",
	},
}

var mtpConfig = gadgetConfigItem{
	order:      3003,
	device:     "ffs.mtp",
	path:       []string{"functions", "ffs.mtp"},
	configPath: []string{"ffs.mtp"},
}
