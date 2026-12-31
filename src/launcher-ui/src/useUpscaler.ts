import { useCallback, useEffect, useRef, useState } from "react";
import { bridge } from "./bridge";
import { errorKey } from "./i18n";
import type { Values } from "./model";

export type UpscalerKind = "dlss" | "fsr";
export interface UpscalerStatus {
  kind: "" | UpscalerKind;
  installed: boolean;
  // Every upscaler whose files are present, not only the one for this card.
  ready: string[];
  busy: boolean;
  received: number;
  total: number;
  failure: string;
  // The NVIDIA driver is older than DLSS accepts.
  oldDriver?: boolean;
}
export const upscalerNames = { dlss: "NVIDIA DLSS", fsr: "AMD FSR" };
export const upscalerVendors = { dlss: "NVIDIA", fsr: "AMD" };
// Rendering at 77% per side is the "Quality" mode of both upscalers in VR.
export const upscalerScale = 0.77;
const postponedKey = "breachline.upscaler.postponed";

export function progressPercent(status: { received: number; total: number }) {
  if (!status.total) return 0;
  return Math.min(100, Math.floor((status.received / status.total) * 100));
}
export function shouldOffer(status: UpscalerStatus, postponed: boolean) {
  return !!status.kind && !status.installed && !postponed;
}
export const upscalerSettings: Record<string, UpscalerKind> = {
  vr_dlss: "dlss",
  vr_fsr3: "fsr",
};
export function enablePatch(kind: UpscalerKind, scale: number): Values {
  return {
    vr_dlss: kind === "dlss",
    vr_fsr3: kind === "fsr",
    vr_renderScale: Math.min(scale || upscalerScale, upscalerScale),
  };
}
// Without an upscaler the reduced scale only blurs the image. A scale the
// player picked since then is kept.
export function disablePatch(
  key: string,
  scale: number,
  previous: number,
): Values {
  return {
    [key]: false,
    ...(scale === upscalerScale ? { vr_renderScale: previous } : {}),
  };
}
// Hides a switch that cannot do anything on this computer.
export function switchVisible(
  key: string,
  on: boolean,
  status: UpscalerStatus | null,
) {
  const kind = upscalerSettings[key];
  return (
    !kind || on || !status?.kind || status.kind === kind ||
    status.ready.includes(kind)
  );
}
const scaleKey = "breachline.upscaler.previousScale";
export function rememberScale(scale: number) {
  try {
    if (scale > upscalerScale) localStorage.setItem(scaleKey, String(scale));
  } catch {
    /* Turning the upscaler off then returns to 100%. */
  }
}
export function previousScale() {
  try {
    const scale = Number(localStorage.getItem(scaleKey));
    return scale > upscalerScale && scale <= 1.2 ? scale : 1;
  } catch {
    return 1;
  }
}
// The game's own anti-aliasing, turned off while an upscaler runs.
const antialiasingKey = "breachline.upscaler.antialiasing";
export function rememberAntialiasing(mode: unknown) {
  try {
    if (typeof mode === "string" && mode !== "None")
      localStorage.setItem(antialiasingKey, mode);
  } catch {
    /* It then stays off until the player turns it on in the game. */
  }
}
export function takeAntialiasing() {
  try {
    const mode = localStorage.getItem(antialiasingKey);
    localStorage.removeItem(antialiasingKey);
    return mode;
  } catch {
    return null;
  }
}
function postponed(kind: string) {
  try {
    return localStorage.getItem(postponedKey) === kind;
  } catch {
    return false;
  }
}

export function useUpscaler(
  gameAvailable: boolean,
  enable: (kind: UpscalerKind) => Promise<boolean>,
) {
  const [status, setStatus] = useState<UpscalerStatus | null>(null);
  const [open, setOpen] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const live = useRef(true);
  const enableRef = useRef(enable);
  enableRef.current = enable;

  useEffect(() => {
    live.current = true;
    if (gameAvailable)
      void bridge!
        .request<UpscalerStatus>("upscaler.status")
        .then((next) => {
          if (!live.current) return;
          setStatus(next);
          setOpen(shouldOffer(next, postponed(next.kind)));
        })
        .catch(() => {});
    return () => {
      live.current = false;
    };
  }, [gameAvailable]);

  const install = useCallback(async () => {
    setError(null);
    try {
      let next = await bridge!.request<UpscalerStatus>("upscaler.install");
      while (live.current && next.busy) {
        setStatus(next);
        await new Promise((resolve) => setTimeout(resolve, 300));
        next = await bridge!.request<UpscalerStatus>("upscaler.status");
      }
      if (!live.current) return;
      if (next.installed && next.kind) {
        // Keep the window busy until the settings are saved as well.
        setStatus({ ...next, busy: true });
        if (await enableRef.current(next.kind)) setOpen(false);
        else setError("error.saveVR");
      } else if (next.failure) setError(next.failure);
      setStatus(next);
    } catch (error) {
      if (live.current) {
        setError(errorKey(error));
        setStatus((current) => current && { ...current, busy: false });
      }
    }
  }, []);
  const cancel = useCallback(() => {
    void bridge!.request("upscaler.cancel").catch(() => {});
  }, []);
  const kind = status?.kind ?? "";
  const postpone = useCallback(() => {
    try {
      // Another graphics card gets its own offer.
      localStorage.setItem(postponedKey, kind);
    } catch {
      /* The offer simply returns next time. */
    }
    setOpen(false);
  }, [kind]);
  const show = useCallback(() => {
    setError(null);
    setOpen(true);
  }, []);
  return { status, open, error, install, cancel, postpone, show };
}
