import { useCallback, useEffect, useRef, useState } from "react";
import { bridge } from "./bridge";
import { errorKey } from "./i18n";

export interface UpscalerStatus {
  kind: "" | "dlss" | "fsr";
  installed: boolean;
  busy: boolean;
  received: number;
  total: number;
  failure: string;
}
export const upscalerNames = { dlss: "NVIDIA DLSS", fsr: "AMD FSR" };
export const upscalerVendors = { dlss: "NVIDIA", fsr: "AMD" };
// Rendering at 77% per side is the "Quality" mode of both upscalers in VR.
export const upscalerScale = 0.77;
const postponedKey = "breachline.upscaler.postponed";

export function progressPercent(status: UpscalerStatus) {
  if (!status.total) return 0;
  return Math.min(100, Math.floor((status.received / status.total) * 100));
}
export function shouldOffer(status: UpscalerStatus, postponed: boolean) {
  return !!status.kind && !status.installed && !postponed;
}
function postponed() {
  try {
    return localStorage.getItem(postponedKey) === "1";
  } catch {
    return false;
  }
}

export function useUpscaler(
  gameAvailable: boolean,
  enable: (kind: "dlss" | "fsr") => Promise<boolean>,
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
          setOpen(shouldOffer(next, postponed()));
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
  const postpone = useCallback(() => {
    try {
      localStorage.setItem(postponedKey, "1");
    } catch {
      /* The offer simply returns next time. */
    }
    setOpen(false);
  }, []);
  const show = useCallback(() => {
    setError(null);
    setOpen(true);
  }, []);
  return { status, open, error, install, cancel, postpone, show };
}
