import assert from "node:assert/strict";
import test from "node:test";
import { follow, type UpdateStatus } from "../src/useUpdate";

const base: UpdateStatus = {
  checking: false,
  version: "1.2.0",
  busy: false,
  applying: false,
  installed: false,
  received: 0,
  total: 100,
  failure: "",
};

test("the installation is followed until it ends", async () => {
  const states = [
    { ...base, busy: true, received: 40 },
    { ...base, busy: true, received: 100, applying: true },
    { ...base, failure: "error.upscalerSave" },
  ];
  const seen: number[] = [];
  const last = await follow(
    async () => states.shift()!,
    (status) => status.busy,
    (status) => {
      seen.push(status.received);
      return true;
    },
    0,
  );
  assert.equal(last.failure, "error.upscalerSave");
  assert.deepEqual(seen, [40, 100, 0]);
});

test("a closed page stops asking", async () => {
  let requests = 0;
  await follow(
    async () => {
      requests++;
      return { ...base, checking: true };
    },
    (status) => status.checking,
    () => false,
    0,
  );
  assert.equal(requests, 1);
});
