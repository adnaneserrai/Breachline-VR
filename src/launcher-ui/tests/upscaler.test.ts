import assert from "node:assert/strict";
import test, { beforeEach } from "node:test";
import {
  previousScale,
  rememberAntialiasing,
  rememberScale,
  takeAntialiasing,
} from "../src/useUpscaler";

const stored = new Map<string, string>();
const storage = {
  getItem: (key: string) => stored.get(key) ?? null,
  setItem: (key: string, value: string) => void stored.set(key, value),
  removeItem: (key: string) => void stored.delete(key),
};
function useStorage(value: unknown) {
  Object.defineProperty(globalThis, "localStorage", { value, configurable: true });
}
beforeEach(() => {
  stored.clear();
  useStorage(storage);
});

test("the render scale from before the upscaler comes back", () => {
  rememberScale(0.9);
  assert.equal(previousScale(), 0.9);
});

test("a scale at or below the upscaler's own is not remembered", () => {
  rememberScale(0.95);
  rememberScale(0.77);
  rememberScale(0.5);
  assert.equal(previousScale(), 0.95);
});

test("a missing or unusable stored scale means 100%", () => {
  assert.equal(previousScale(), 1);
  for (const value of ["", "text", "0.5", "3"]) {
    stored.set("breachline.upscaler.previousScale", value);
    assert.equal(previousScale(), 1);
  }
});

test("the game's anti-aliasing is given back once", () => {
  rememberAntialiasing("SMAA 1x");
  assert.equal(takeAntialiasing(), "SMAA 1x");
  assert.equal(takeAntialiasing(), null);
});

test("anti-aliasing that was already off is not remembered", () => {
  rememberAntialiasing("None");
  rememberAntialiasing(undefined);
  assert.equal(takeAntialiasing(), null);
});

test("blocked storage never stops the launcher", () => {
  const blocked = () => {
    throw new Error("blocked");
  };
  useStorage({ getItem: blocked, setItem: blocked, removeItem: blocked });
  rememberScale(1);
  rememberAntialiasing("SMAA 1x");
  assert.equal(previousScale(), 1);
  assert.equal(takeAntialiasing(), null);
});
