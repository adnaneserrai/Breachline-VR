import type { Translate } from "../i18n";
import type { Notice } from "../useSettings";
import { MotionSurface } from "./MotionSurface";
import { Mark } from "./Mark";

export function HomePage({
  t,
  product,
  runtime,
  choices,
  launching,
  checking,
  launchDisabled,
  runtimeDisabled,
  notice,
  onRuntimeChange,
  onLaunch,
}: {
  t: Translate;
  product: string;
  runtime: string;
  choices: Array<{ value: string; labelKey: string }>;
  launching: boolean;
  checking: boolean;
  launchDisabled: boolean;
  runtimeDisabled: boolean;
  notice: Notice | null;
  onRuntimeChange: (value: string) => void;
  onLaunch: () => void;
}) {
  return (
    <section className="home-page">
      <div className="home-poster">
        <Mark className="home-mark" standing />
        <div className="home-identity">
          <h1>{product}</h1>
          <p className="home-tagline">{t("home.tagline")}</p>
        </div>
        {notice && (
          <p
            className={`status home-status${notice.error ? " error" : ""}`}
            role={notice.error ? "alert" : "status"}
          >
            {t(notice.key, notice.values)}
          </p>
        )}
      </div>
      <MotionSurface as="div" className="home-controls">
        <button
          className="home-launch"
          disabled={launchDisabled}
          onClick={onLaunch}
        >
          {t(
            checking
              ? "preflight.checking"
              : launching
                ? "launcher.launching"
                : "launcher.launch",
          )}
        </button>
        <div className="home-runtime">
          <label htmlFor="vr_runtimeBackend">{t("launcher.runtime")}</label>
          <select
            id="vr_runtimeBackend"
            value={runtime}
            aria-label={t("launcher.runtime")}
            disabled={runtimeDisabled}
            onChange={(event) => onRuntimeChange(event.currentTarget.value)}
          >
            {choices.map((choice) => (
              <option key={choice.value} value={choice.value}>
                {t(choice.labelKey)}
              </option>
            ))}
          </select>
        </div>
      </MotionSurface>
    </section>
  );
}
