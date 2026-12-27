import { useEffect, useState } from "react";
import { useInterval } from "usehooks-ts";
import { useReactAt } from "i18n-auto-extractor/react";
import { CheckOutlined } from "@ant-design/icons";
import NetworkSVG from "@assets/second/network.svg?react";

import BottomPopoverButton from "@components/PopoverButton";
import { useJsonRpc } from "@/hooks/useJsonRpc";
import { dark_bd_style, dark_bg2_style } from "@/layout/theme_color";

type Mode = "bridge" | "nat" | "off";
interface SharedNetworkState {
  mode: Mode;
  automatic: boolean;
  working: boolean;
}

// Los mismos colores que la casilla NET de la pantalla del KVM.
const COLORS: Record<Mode, string> = {
  bridge: "rgba(0, 205, 27, 1)",
  nat: "rgba(160, 105, 245, 1)",
  off: "rgba(205, 205, 205, 1)",
};
const NOT_WORKING = "rgba(255, 77, 79, 1)";

// Red compartida por USB con el equipo conectado (usbnet.sh en el KVM). Sin
// respuesta (kvm_app sin esta función) no se enseña.
export default function SharedNetworkSelect() {
  const { $at } = useReactAt();
  const [send] = useJsonRpc();
  const [state, setState] = useState<SharedNetworkState | null>(null);

  const refresh = () => {
    send("getSharedNetwork", {}, resp => {
      if ("error" in resp) return;
      setState(resp.result as SharedNetworkState);
    });
  };
  useEffect(refresh, [send]);
  useInterval(refresh, 3000);

  if (!state) return null;

  const options: { mode: Mode; label: string; help: string }[] = [
    { mode: "bridge", label: $at("Bridge"), help: $at("The router gives the computer its IP") },
    { mode: "nat", label: $at("NAT"), help: $at("The computer stays behind the KVM") },
    { mode: "off", label: $at("Disabled"), help: $at("The computer has no network") },
  ];
  const color = state.mode === "off" ? "inherit" : state.working ? COLORS[state.mode] : NOT_WORKING;

  return (
    <>
      <BottomPopoverButton
        align="right"
        buttonIconNode={
          <div className="flex items-center gap-x-2" style={{ color }}>
            <NetworkSVG fontSize={16} />
            <span className="relative top-px whitespace-nowrap">{$at("Shared Network")}</span>
          </div>
        }
        panelContent={
          <div className={`${dark_bg2_style} border ${dark_bd_style} rounded shadow-lg`} style={{ width: 285 }}>
            {options.map(({ mode, label, help }) => (
              <div
                key={mode}
                onClick={() => send("setSharedNetworkMode", { mode }, refresh)}
                className="flex cursor-pointer items-center gap-x-3 px-3 py-2 text-xs hover:bg-[rgba(0,0,0,0.04)] dark:hover:bg-[rgba(255,255,255,0.08)]"
              >
                <span className="h-[7px] w-[7px] shrink-0 rounded-full" style={{ backgroundColor: COLORS[mode] }} />
                <div className="grow">
                  <div>{label}</div>
                  <div className="opacity-60">{help}</div>
                </div>
                {state.mode === mode && <CheckOutlined style={{ fontSize: 12 }} />}
              </div>
            ))}
            {(state.automatic || (state.mode !== "off" && !state.working)) && (
              <div className={`border-t ${dark_bd_style} px-3 py-2 text-xs opacity-80`}>
                {state.working
                  ? $at("The router did not give an IP, so it switched to NAT. Choose Bridge to try again.")
                  : $at("Not working: check the USB connection and the KVM network cable.")}
              </div>
            )}
          </div>
        }
      />
      <div style={{ width: "1px", height: "100%" }} className="bg-[rgba(229,229,229,1)] dark:bg-[rgba(56,56,56,1)]" />
    </>
  );
}
