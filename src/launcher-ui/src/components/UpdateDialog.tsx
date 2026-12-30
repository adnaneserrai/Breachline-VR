import type { Translate } from "../i18n";
import { progressPercent } from "../useUpscaler";
import type { UpdateStatus } from "../useUpdate";
import { LauncherDialog } from "./LauncherDialog";

export function UpdateDialog({
  status,
  error,
  t,
  onRetry,
  onCancel,
  onClose,
}: {
  status: UpdateStatus;
  error: string | null;
  t: Translate;
  onRetry: () => void;
  onCancel: () => void;
  onClose: () => void;
}) {
  const percent = progressPercent(status);
  const applying = status.applying || status.installed;
  const label = applying
    ? t("update.installing")
    : t("upscaler.progress", { percent });
  return (
    <LauncherDialog
      className="upscaler-dialog"
      titleId="update-title"
      descriptionId="update-content"
      busy={!error}
      onClose={onClose}
    >
      <div className="preflight-heading">
        <h1 id="update-title" className="display-heading">
          {t("update.title", { version: status.version })}
        </h1>
      </div>
      <div id="update-content" className="notice-content">
        {error ? (
          <p className="status error" role="alert">
            {t(error)}
          </p>
        ) : (
          <>
            <p>{t("update.text")}</p>
            <div className="upscaler-progress">
              <progress
                max={100}
                value={applying ? 100 : percent}
                aria-label={label}
              />
              <span role="status">{label}</span>
            </div>
          </>
        )}
      </div>
      <div className="preflight-actions">
        <button
          className="button ghost"
          type="button"
          disabled={!error && applying}
          onClick={error ? onClose : onCancel}
        >
          {t(error ? "upscaler.later" : "upscaler.cancel")}
        </button>
        {error && !status.installed && (
          <button className="button primary" type="button" onClick={onRetry}>
            {t("common.retry")}
          </button>
        )}
      </div>
    </LauncherDialog>
  );
}
