import { useEffect, useRef } from "react";
import type { Translate } from "../i18n";
import {
  progressPercent,
  upscalerNames,
  upscalerVendors,
  type UpscalerStatus,
} from "../useUpscaler";
import { LauncherDialog } from "./LauncherDialog";

export function UpscalerDialog({
  status,
  error,
  t,
  onInstall,
  onCancel,
  onLicence,
  onClose,
}: {
  status: UpscalerStatus & { kind: "dlss" | "fsr" };
  error: string | null;
  t: Translate;
  onInstall: () => void;
  onCancel: () => void;
  onLicence: () => void;
  onClose: () => void;
}) {
  const vendor = upscalerVendors[status.kind];
  const percent = progressPercent(status);
  const installButton = useRef<HTMLButtonElement>(null);
  // The dialog would otherwise focus its first control, the licence link.
  useEffect(() => {
    if (!status.busy) installButton.current?.focus();
  }, [status.busy]);
  return (
    <LauncherDialog
      className="upscaler-dialog"
      titleId="upscaler-title"
      descriptionId="upscaler-content"
      busy={status.busy}
      onClose={onClose}
    >
      <div className="preflight-heading">
        <h1 id="upscaler-title" className="display-heading">
          {t("upscaler.title", { name: upscalerNames[status.kind] })}
        </h1>
      </div>
      <div id="upscaler-content" className="notice-content">
        <p>{t(`upscaler.${status.kind}`)}</p>
        <p>
          {t("upscaler.download", {
            size: Math.round(status.total / 1e6),
            vendor,
          })}
        </p>
        {status.oldDriver && (
          <p className="status error">{t("upscaler.oldDriver")}</p>
        )}
        <p className="hint">
          {t("upscaler.licence", { vendor })}{" "}
          <button className="text-link" type="button" onClick={onLicence}>
            {t("upscaler.readLicence")}
          </button>
        </p>
        {status.busy && (
          <div className="upscaler-progress">
            <progress
              max={100}
              value={percent}
              aria-label={t("upscaler.progress", { percent })}
            />
            <span role="status">{t("upscaler.progress", { percent })}</span>
          </div>
        )}
        {error && (
          <p className="status error" role="alert">
            {t(error)}
          </p>
        )}
      </div>
      <div className="preflight-actions">
        {status.busy ? (
          <button className="button ghost" type="button" onClick={onCancel}>
            {t("upscaler.cancel")}
          </button>
        ) : (
          <>
            <button
              className="button ghost"
              type="button"
              data-upscaler-later
              onClick={onClose}
            >
              {t("upscaler.later")}
            </button>
            <button
              className="button primary"
              type="button"
              data-upscaler-install
              ref={installButton}
              onClick={onInstall}
            >
              {t(error ? "common.retry" : "upscaler.install")}
            </button>
          </>
        )}
      </div>
    </LauncherDialog>
  );
}
