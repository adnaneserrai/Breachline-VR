import { useCallback, useEffect, useRef, useState } from "react";
import { bridge } from "./bridge";
import { errorKey } from "./i18n";

export interface UpdateStatus {
  checking: boolean;
  // The newer version, or empty when this one is up to date.
  version: string;
  busy: boolean;
  applying: boolean;
  installed: boolean;
  received: number;
  total: number;
  failure: string;
}
const wait = (time: number) =>
  new Promise((resolve) => setTimeout(resolve, time));

// Repeats a request until the client has finished its work.
export async function follow(
  request: () => Promise<UpdateStatus>,
  unfinished: (status: UpdateStatus) => boolean,
  onProgress: (status: UpdateStatus) => boolean,
  delay: number,
) {
  let status = await request();
  while (onProgress(status) && unfinished(status)) {
    await wait(delay);
    status = await request();
  }
  return status;
}

export function useUpdate(enabled: boolean, prepare: () => Promise<boolean>) {
  const [status, setStatus] = useState<UpdateStatus | null>(null);
  const [open, setOpen] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const live = useRef(true);
  const prepareRef = useRef(prepare);
  prepareRef.current = prepare;
  const show = useCallback((next: UpdateStatus) => {
    if (live.current) setStatus(next);
    return live.current;
  }, []);
  const read = useCallback(
    () => bridge!.request<UpdateStatus>("update.status"),
    [],
  );

  useEffect(() => {
    live.current = true;
    // Without a connection there is simply no button.
    if (enabled)
      void follow(read, (next) => next.checking, show, 500).catch(() => {});
    return () => {
      live.current = false;
    };
  }, [enabled, read, show]);

  const install = useCallback(async () => {
    setError(null);
    try {
      // Settings that are still being saved would be lost at the restart.
      if (!(await prepareRef.current())) return;
      setOpen(true);
      show(await bridge!.request<UpdateStatus>("update.install"));
      // After a success the client closes this window and opens the new one.
      const next = await follow(
        read,
        (current) => current.busy || (current.installed && !current.failure),
        show,
        300,
      );
      if (!live.current) return;
      if (next.failure) setError(next.failure);
      else setOpen(false);
    } catch (error) {
      if (!live.current) return;
      setOpen(true);
      setError(errorKey(error));
      setStatus((current) => current && { ...current, busy: false });
    }
  }, [read, show]);
  const cancel = useCallback(() => {
    void bridge!.request("update.cancel").catch(() => {});
  }, []);
  const close = useCallback(() => setOpen(false), []);
  return { status, open, error, install, cancel, close };
}
