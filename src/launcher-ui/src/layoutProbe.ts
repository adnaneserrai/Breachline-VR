import { createElement } from "react";
import { createRoot } from "react-dom/client";
import { flushSync } from "react-dom";
import { MotionSurface } from "./components/MotionSurface";

function finishFiniteAnimations(animations = document.getAnimations()) {
  for (const animation of animations)
    if (Number.isFinite(animation.effect?.getComputedTiming().endTime)) animation.finish();
}

async function untilVisible(selector: string) {
  if (document.querySelector(selector)) return;
  await new Promise<void>((resolve, reject) => {
    const observer = new MutationObserver(() => {
      if (!document.querySelector(selector)) return;
      clearTimeout(timer);
      observer.disconnect();
      resolve();
    });
    const timer = setTimeout(() => {
      observer.disconnect();
      reject(new Error(`Launcher page did not appear: ${selector}`));
    }, 5000);
    observer.observe(document.body, { childList: true, subtree: true });
  });
}

export async function inspectPageTransitions() {
  const buttons = [...document.querySelectorAll<HTMLButtonElement>(".main-navigation > button")];
  if (buttons.length < 5) throw new Error("Launcher navigation is unavailable");
  const previous = buttons.findIndex((button) => button.hasAttribute("aria-current"));
  const select = (index: number) => flushSync(() => buttons[index].click());
  select(2);
  const title = (page: string) => !!document.querySelector(`${page} .page-heading h1`)?.textContent;
  const languageTitle = title(".language-page");
  select(4);
  const aboutTitle = title(".about-page");
  const aboutCredits = [...document.querySelectorAll(".about-page .credits-group")].every((group) =>
    !!group.querySelector("h2")?.textContent && !!group.querySelector("li")?.textContent);
  select(3);
  await untilVisible(".help-page .page-heading h1");
  const helpTitle = title(".help-page");
  const help = document.querySelector<HTMLElement>(".help-page")!;
  finishFiniteAnimations();
  const chrome = [".page-heading", ".help-search", ".sub-navigation"]
    .map((selector) => help.querySelector<HTMLElement>(selector)!);
  const chromeBounds = chrome.map((element) => element.getBoundingClientRect());
  flushSync(() => document.querySelectorAll<HTMLButtonElement>(".help-page .sub-navigation button")[1].click());
  const helpContent = help.querySelector<HTMLElement>(".help-content")!;
  const fade = helpContent.getAnimations().find((animation) => animation.id === "launcher-enter");
  if (!fade) throw new Error("Help category fade animation is unavailable");
  fade.pause();
  fade.currentTime = Number(fade.effect!.getTiming().duration) / 2;
  const fadeStyle = getComputedStyle(helpContent);
  const helpFadeOnly = Number(fadeStyle.opacity) > 0 && Number(fadeStyle.opacity) < 1 &&
    new DOMMatrixReadOnly(fadeStyle.transform).m41 === 0 &&
    new DOMMatrixReadOnly(fadeStyle.transform).m42 === 0;
  const helpChromeStable = getComputedStyle(help).opacity === "1" &&
    !help.getAnimations().some((animation) => animation.id === "launcher-enter") &&
    chrome.every((element, index) => {
      const bounds = element.getBoundingClientRect();
      return element.isConnected && getComputedStyle(element).opacity === "1" &&
        bounds.x === chromeBounds[index].x && bounds.y === chromeBounds[index].y;
    });
  fade.finish();
  select(1);
  const categories = [...document.querySelectorAll<HTMLButtonElement>(".settings-navigation button")];
  const previousCategory = categories.findIndex((button) => button.hasAttribute("aria-current"));
  flushSync(() => categories[0].click());
  const settingsTitle = title(".settings-page");
  const fixture = document.createElement("div");
  fixture.style.cssText = "position:fixed;visibility:hidden;pointer-events:none";
  document.body.append(fixture);
  const root = createRoot(fixture);
  function direction(key: number, motion: "from-left" | "from-right") {
    flushSync(() => root.render(createElement(MotionSurface, { as: "div", motionKey: key, motion }, "guide")));
    const surface = fixture.firstElementChild!;
    const animation = surface.getAnimations().find((item) => item.id === "launcher-enter");
    if (!animation) throw new Error("Quick Guide direction animation is unavailable");
    animation.pause();
    animation.currentTime = Number(animation.effect!.getTiming().duration) / 2;
    return new DOMMatrixReadOnly(getComputedStyle(surface).transform).m41;
  }
  let forwardX = 0, backX = 0;
  try {
    forwardX = direction(1, "from-right");
    backX = direction(2, "from-left");
  } finally {
    flushSync(() => root.unmount());
    fixture.remove();
  }
  if (previousCategory >= 0) flushSync(() => categories[previousCategory].click());
  if (previous >= 0) select(previous);
  finishFiniteAnimations();
  const result = { languageTitle, aboutTitle, aboutCredits, helpTitle, helpFadeOnly, helpChromeStable,
    settingsTitle, forwardX, backX };
  return { ...result, ok: languageTitle && aboutTitle && aboutCredits && helpTitle && helpFadeOnly &&
    helpChromeStable && settingsTitle && forwardX > 0 && backX < 0 };
}

export function inspectStartupNotice(version: string) {
  const dialog = document.querySelector<HTMLDialogElement>(".startup-notice")!;
  finishFiniteAnimations();
  const bounds = dialog.getBoundingClientRect();
  const content = dialog.querySelector<HTMLElement>(".notice-content")!;
  const text = content.innerText;
  const result = {
    modal: dialog.matches(":modal"),
    version: text.includes(version) && !!version,
    paragraphs: content.querySelectorAll("p").length === 3,
    diagnostics: text.includes("Ctrl+Shift+F8"),
    fits: bounds.left >= 0 && bounds.top >= 0 && bounds.right <= innerWidth && bounds.bottom <= innerHeight,
    contentFits: content.scrollWidth <= content.clientWidth + 1,
    dismissed: false,
  };
  flushSync(() => dialog.querySelector<HTMLButtonElement>("[data-notice-close]")!.click());
  result.dismissed = !document.querySelector(".startup-notice");
  return { ...result, ok: Object.values(result).every(Boolean) };
}

function hasFocusRule() {
  return [...document.styleSheets].some((sheet) => [...sheet.cssRules].some((rule) =>
    rule instanceof CSSStyleRule && rule.selectorText.includes(":focus-visible") &&
    /^2px solid|solid 2px/.test(rule.style.outline || rule.style.getPropertyValue("outline"))));
}

// The native smoke run uses an isolated, hidden window and never loads the game.
// Keyboard users must always see where they are.
function focusVisible() {
  const button = document.querySelector<HTMLButtonElement>(
    '.main-navigation button[aria-current="page"]',
  );
  if (!button) return false;
  const previous = document.activeElement;
  button.focus({ preventScroll: true, focusVisible: true } as FocusOptions);
  const style = getComputedStyle(button);
  // A hidden window never has the keyboard focus, so :focus-visible cannot match
  // there. Check the style rule itself in that case.
  const visible = document.hasFocus()
    ? style.outlineStyle === "solid" && parseFloat(style.outlineWidth) >= 2
    : hasFocusRule();
  button.blur();
  if (previous instanceof HTMLElement) previous.focus({ preventScroll: true });
  return visible;
}

export async function inspectLauncherMotion() {
  const current = document.querySelector<HTMLButtonElement>(
    '.main-navigation button[aria-current="page"]',
  );
  const alternate = document.querySelector<HTMLButtonElement>(
    ".main-navigation button:last-of-type",
  );
  if (!current || !alternate || current === alternate)
    throw new Error("Page navigation is unavailable");
  const entries = () =>
    document
      .getAnimations()
      .filter((animation) => animation.id === "launcher-enter");
  flushSync(() => alternate.click());
  const entering = entries();
  const frames = entering.map((animation) => {
    const effect = animation.effect as KeyframeEffect;
    const duration = Number(effect.getTiming().duration);
    animation.pause();
    animation.currentTime = duration / 4;
    const style = getComputedStyle(effect.target as Element);
    return {
      durationMs: duration,
      opacity: Number(style.opacity),
      offsetY: new DOMMatrixReadOnly(style.transform).m42,
    };
  });
  flushSync(() => current.click());
  const interrupted = entering.every(
    (animation) => animation.playState === "idle",
  );
  // A hidden WebView suspends animation frames. Finish the finite UI effects
  // explicitly so geometry is measured at rest without a wall-clock wait.
  finishFiniteAnimations();
  const durations = getComputedStyle(current)
    .transitionDuration.split(",")
    .map(parseFloat);
  const result = {
    pageEnter: entering.length > 0,
    visibleFrames:
      matchMedia("(prefers-reduced-motion: reduce)").matches ||
      frames.length > 0 &&
      frames.every(
        (frame) =>
          frame.durationMs >= 100 &&
          frame.durationMs <= 500 &&
          frame.opacity > 0 &&
          frame.opacity < 0.99 &&
          frame.offsetY > 0.1,
      ),
    frames,
    interrupted,
    controlTransitions: durations.some((value) => value > 0),
  };
  return {
    ...result,
    ok:
      result.pageEnter &&
      result.visibleFrames &&
      result.interrupted &&
      result.controlTransitions,
  };
}

export function inspectLauncherSelect() {
  const controls = [...document.querySelectorAll<HTMLSelectElement>("select")];
  const result = {
    supported: CSS.supports("appearance", "base-select"),
    styled:
      controls.length > 0 &&
      controls.every((control) => {
        const style = getComputedStyle(control);
        const picker = getComputedStyle(control, "::picker(select)");
        const option = control.querySelector("option");
        return (
          style.appearance === "base-select" &&
          picker.borderTopLeftRadius === "0px" &&
          picker.transitionProperty.includes("opacity") &&
          picker.maxBlockSize === "stretch" &&
          !!option &&
          getComputedStyle(option).fontWeight === "400"
        );
      }),
  };
  return { ...result, ok: result.supported && result.styled };
}

export async function inspectLaunchDialog() {
  function until(predicate: () => boolean) {
    return new Promise<void>((resolve, reject) => {
      const observer = new MutationObserver(check);
      const timer = setTimeout(() => {
        observer.disconnect();
        reject(new Error("Preflight dialog timed out"));
      }, 5000);
      function check() {
        if (!predicate()) return;
        clearTimeout(timer);
        observer.disconnect();
        resolve();
      }
      observer.observe(document.body, {
        childList: true,
        subtree: true,
        attributes: true,
      });
      check();
    });
  }
  const original = document.querySelector<HTMLButtonElement>(
    '.main-navigation button[aria-current="page"]',
  )!;
  const home = document.querySelector<HTMLButtonElement>(
    ".main-navigation button",
  )!;
  flushSync(() => home.click());
  document.querySelector<HTMLButtonElement>(".home-launch")!.click();
  await until(() => !!document.querySelector(".preflight-dialog[open]"));
  const dialog =
    document.querySelector<HTMLDialogElement>(".preflight-dialog")!;
  finishFiniteAnimations();
  const bounds = dialog.getBoundingClientRect();
  const result = {
    modal: dialog.matches(":modal"),
    errorIcons:
      dialog.querySelectorAll('[data-severity="error"] svg').length > 0,
    warningIcons:
      dialog.querySelectorAll('[data-severity="warning"] svg').length > 0,
    ssaaBlocks: !!dialog.querySelector(
      '[data-issue="ssaa"][data-severity="error"]',
    ),
    noSuppression: !dialog.querySelector('input[type="checkbox"]'),
    fits:
      bounds.left >= 0 &&
      bounds.top >= 0 &&
      bounds.right <= innerWidth &&
      bounds.bottom <= innerHeight,
    loaderRestored: false,
  };
  dialog
    .querySelector<HTMLButtonElement>('[data-fix="loader.openxr"]')!
    .click();
  await until(
    () =>
      dialog.getAttribute("aria-busy") !== "true" &&
      !dialog.querySelector('[data-issue="loader.openxr"]'),
  );
  result.loaderRestored = !!dialog.querySelector('[data-issue="game.binary"]');
  flushSync(() =>
    dialog.querySelector<HTMLButtonElement>("[data-preflight-close]")!.click(),
  );
  flushSync(() => original.click());
  finishFiniteAnimations();
  return { ...result, ok: Object.values(result).every(Boolean) };
}

export function inspectLauncherLayout() {
  const tabs = document.querySelector<HTMLElement>(".settings-navigation");
  const content = document.querySelector<HTMLElement>(".settings-page");
  const workspace = document.querySelector<HTMLElement>(".workspace");
  if (!tabs || !content || !workspace)
    throw new Error("Settings layout is unavailable");
  const before = tabs.getBoundingClientRect();
  const viewport = workspace.getBoundingClientRect();
  const previousScroll = content.scrollTop;
  content.scrollTop = content.scrollHeight;
  const after = tabs.getBoundingClientRect();
  const buttonsVisible = [...tabs.querySelectorAll("button")].every(
    (button) => {
      const rect = button.getBoundingClientRect();
      return rect.top >= viewport.top - 1 && rect.bottom <= viewport.bottom + 1;
    },
  );
  const result = {
    viewport: [window.innerWidth, window.innerHeight],
    contentScrolls: content.scrollTop > 0,
    tabsStable:
      Math.abs(before.top - after.top) < 1 &&
      Math.abs(before.bottom - after.bottom) < 1,
    tabsFit:
      before.top >= viewport.top - 1 &&
      before.bottom <= viewport.bottom + 1 &&
      buttonsVisible,
    workspaceFits: workspace.scrollHeight <= workspace.clientHeight + 1,
    footerHidden: !document.querySelector(".app-footer"),
    resetVisible: (() => {
      const reset = document
        .getElementById("vr-reset")!
        .getBoundingClientRect();
      return (
        reset.left >= viewport.left &&
        reset.bottom <= viewport.bottom + 1 &&
        reset.top >= viewport.top - 1 &&
        reset.right <= viewport.right + 1 &&
        reset.left >= before.right - 1
      );
    })(),
    dark: getComputedStyle(document.documentElement).colorScheme === "dark",
    controls: document.querySelectorAll(".window-control").length === 3,
    calibrationRows: (() => {
      const rows = [...document.querySelectorAll(".calibration-row")];
      const independent = !!content.querySelector<HTMLInputElement>('#vr_handAnglesIndependent, #vr_standardHandAnglesIndependent')?.checked;
      return rows.length === (independent ? 3 : 2) && rows.every((row) => {
        const inputs = [...row.querySelectorAll("input")].map((input) => input.getBoundingClientRect());
        return inputs.length === 3 && inputs.every((bounds) =>
          Math.abs(bounds.top - inputs[0].top) < 1 && bounds.width >= 60 &&
          bounds.left >= viewport.left && bounds.right <= viewport.right);
      });
    })(),
    worldSizeFirst: content.querySelector('[id^="vr_"]')?.id === "vr_worldScale" &&
      content.querySelector<HTMLInputElement>("#vr_worldScale")?.value === "100" &&
      content.querySelector<HTMLInputElement>("#vr_worldScale")?.validity.valid &&
      !!content.querySelector("#vr_controllerPoseMode"),
    calibrationCommands: [...content.querySelectorAll(".calibration-command code")].length ===
      (content.querySelector<HTMLInputElement>('#vr_handAnglesIndependent, #vr_standardHandAnglesIndependent')?.checked ? 9 : 6),
    focusVisible: focusVisible(),
  };
  content.scrollTop = previousScroll;
  return {
    ...result,
    ok:
      result.contentScrolls &&
      result.tabsStable &&
      result.tabsFit &&
      result.workspaceFits &&
      result.footerHidden &&
      result.resetVisible &&
      result.dark &&
      result.controls &&
      result.calibrationRows &&
      result.worldSizeFirst &&
      result.calibrationCommands &&
      result.focusVisible,
  };
}

export function inspectCampaignUnlock() {
  const navigation = document.querySelector(".settings-navigation");
  const previous = navigation?.querySelector<HTMLButtonElement>('[aria-current="page"]');
  const cheats = navigation?.querySelector<HTMLButtonElement>('button[data-category="cheats"]');
  if (!previous || !cheats) throw new Error("Cheats navigation is unavailable");
  flushSync(() => cheats.click());
  finishFiniteAnimations();
  const page = document.querySelector<HTMLElement>(".settings-page")!;
  const control = page.querySelector<HTMLInputElement>("#campaign-unlock");
  const bounds = control?.closest(".switch")?.getBoundingClientRect();
  const groups = [...page.querySelectorAll<HTMLElement>(".setting-group")];
  const groupOf = (name: string) => document.getElementById(name)?.closest(".setting-group");
  const result = {
    first: page.querySelector(".setting-row input") === control && !!control,
    defaultOff: control?.checked === false,
    boolean: control?.type === "checkbox",
    descriptionAtHeading: !!page.querySelector(".page-heading > .hint")?.textContent && !page.querySelector(".cheat-notice"),
    fits: !!bounds && bounds.left >= 0 && bounds.right <= innerWidth && page.scrollWidth <= page.clientWidth + 1,
    playerGroup: groups[0]?.dataset.settingGroup === "settings.playerAttributes" &&
      groupOf("vr_cheatHealth") === groups[0] && groupOf("vr_cheatNotarget") === groups[0],
    weaponGroup: groups[1]?.dataset.settingGroup === "settings.weaponHandling" &&
      groupOf("vr_cheatAmmo") === groups[1] && groupOf("vr_recoil") === groups[1],
  };
  flushSync(() => previous.click());
  finishFiniteAnimations();
  return { ...result, ok: Object.values(result).every(Boolean) };
}

export function inspectNativeComfort() {
  const navigation = document.querySelector(".settings-navigation");
  const previous = navigation?.querySelector<HTMLButtonElement>('[aria-current="page"]');
  const basics = navigation?.querySelector<HTMLButtonElement>('button[data-category="basics"]');
  const other = navigation?.querySelector<HTMLButtonElement>('button[data-category="other"]');
  const debug = navigation?.querySelector<HTMLButtonElement>('button[data-category="debug"]');
  if (!previous || !basics || !other || !debug) throw new Error("Settings probe navigation is unavailable");
  flushSync(() => basics.click());
  finishFiniteAnimations();
  const names = ["r_dof_limit", "r_mbLimit"];
  const result = {
    controls: names.every((name) => {
      const control = document.getElementById(name) as HTMLInputElement | null;
      return control?.type === "checkbox" && !control.checked && !control.disabled;
    }),
    descriptions: names.every((name) => {
      const hint = document.getElementById(`hint-${name}`)?.textContent;
      return !!hint && !hint.startsWith("settings.");
    }),
    fits: names.every((name) => {
      const row = document.getElementById(name)?.closest(".setting-row");
      const bounds = row?.getBoundingClientRect();
      return !!bounds && bounds.left >= 0 && bounds.right <= innerWidth &&
        row!.scrollWidth <= row!.clientWidth + 1;
    }),
    subtitleSecond: false,
    subtitleDefaultOn: false,
    subtitleDescription: false,
    riskFirst: false,
    feedbackPresets: false,
  };
  flushSync(() => other.click());
  finishFiniteAnimations();
  const feedback = document.getElementById("vr_killfeedStyle") as HTMLSelectElement | null;
  result.feedbackPresets = !!feedback && feedback.value === "mw2019" &&
    [...feedback.options].map((option) => option.value).join(",") === "off,bocw,mw_classic,mw2019,mw2022,mw2023" &&
    [...feedback.options].every((option) => !!option.text && !option.text.startsWith("choice."));
  const subtitle = document.getElementById("vr_subtitles") as HTMLInputElement | null;
  const controls = document.querySelectorAll<HTMLInputElement | HTMLSelectElement>(".setting-row input, .setting-row select");
  result.subtitleSecond = !!subtitle && controls[1] === subtitle;
  result.subtitleDefaultOn = subtitle?.type === "checkbox" && subtitle.checked && !subtitle.disabled;
  const hint = document.getElementById("hint-vr_subtitles")?.textContent;
  result.subtitleDescription = !!hint && !hint.startsWith("settings.");
  flushSync(() => debug.click());
  finishFiniteAnimations();
  const firstGroup = document.querySelector<HTMLElement>(".settings-page .setting-group");
  result.riskFirst = firstGroup?.dataset.settingGroup === "settings.riskHeading" &&
    !!firstGroup.querySelector("button.button");
  flushSync(() => previous.click());
  finishFiniteAnimations();
  return { ...result, ok: Object.values(result).every(Boolean) };
}

// The picture is packed into the program; a wrong path would only show as black.
async function artworkLoads(shell: HTMLElement) {
  const source = /url\("(.+?)"\)/.exec(getComputedStyle(shell).backgroundImage)?.[1];
  if (!source) return false;
  const image = new Image();
  // Not decode(): a hidden window may never finish it.
  return new Promise<boolean>((resolve) => {
    image.onload = () => resolve(image.naturalWidth >= 1200);
    image.onerror = () => resolve(false);
    image.src = source;
  });
}

export async function inspectHomeLayout() {
  const home = document.querySelector<HTMLElement>(".home-page");
  const scene = home?.querySelector<HTMLElement>(".home-poster");
  const shell = document.querySelector<HTMLElement>(".launcher-shell");
  if (!home || !scene || !shell) throw new Error("Start page is unavailable");
  const controls = home.querySelector<HTMLElement>(".home-controls")!;
  const content = controls.getBoundingClientRect();
  const bounds = scene.getBoundingClientRect();
  const pageBounds = home.getBoundingClientRect();
  const heading = home.querySelector<HTMLElement>(".home-identity h1")!;
  const identity = home
    .querySelector<HTMLElement>(".home-identity")!
    .getBoundingClientRect();
  const result = {
    viewport: [window.innerWidth, window.innerHeight],
    title: heading.scrollWidth <= scene.clientWidth && parseFloat(getComputedStyle(heading).fontSize) >= 36,
    artwork: await artworkLoads(shell),
    launch: home.querySelectorAll("button").length === 1,
    runtime: home.querySelectorAll("select").length === 1,
    footerHidden: !document.querySelector(".app-footer"),
    identityFits:
      identity.left >= bounds.left &&
      identity.top >= bounds.top &&
      identity.bottom <= bounds.bottom &&
      identity.right <= bounds.right,
    resizeGrips: (() => {
      const grips = [...document.querySelectorAll<HTMLElement>(".window-resize")];
      // The WebView viewport can be fractional CSS pixels at non-integer DPI.
      const viewport = document.body.getBoundingClientRect();
      return grips.length === 8 && grips.every((grip) => {
        const rect = grip.getBoundingClientRect();
        return rect.width >= 6 && rect.height >= 6 &&
          rect.left >= 0 && rect.top >= 0 &&
          rect.right <= viewport.right && rect.bottom <= viewport.bottom &&
          document.elementFromPoint(rect.left + rect.width / 2, rect.top + rect.height / 2) === grip;
      });
    })(),
    resizeGripDetails: [...document.querySelectorAll<HTMLElement>(".window-resize")].map((grip) => {
      const rect = grip.getBoundingClientRect();
      return { edge: grip.className, bounds: rect.toJSON(),
        target: document.elementFromPoint(rect.left + rect.width / 2, rect.top + rect.height / 2)?.className };
    }),
    controlsFit:
      content.left >= pageBounds.left &&
      content.right <= pageBounds.right + 1 &&
      content.top >= bounds.bottom - 1 &&
      content.bottom <= pageBounds.bottom + 1 &&
      controls.scrollWidth <= controls.clientWidth + 1,
    dark: getComputedStyle(document.documentElement).colorScheme === "dark",
    controls: document.querySelectorAll(".window-control").length === 3,
    focusVisible: focusVisible(),
  };
  return {
    ...result,
    ok:
      result.title &&
      result.artwork &&
      result.resizeGrips &&
      result.launch &&
      result.runtime &&
      result.footerHidden &&
      result.identityFits &&
      result.controlsFit &&
      result.dark &&
      result.controls &&
      result.focusVisible,
  };
}
