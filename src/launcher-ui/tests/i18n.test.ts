import assert from "node:assert/strict";
import test from "node:test";
import { catalogs, errorKey, translator } from "../src/i18n";

test("every language has the same texts as English", () => {
  const keys = Object.keys(catalogs.en).sort();
  for (const [language, catalog] of Object.entries(catalogs))
    assert.deepEqual(Object.keys(catalog).sort(), keys, language);
});

test("translations keep the placeholders of the English text", () => {
  const names = (text: string) => (text.match(/\{\w+\}/g) ?? []).sort();
  for (const [language, catalog] of Object.entries(catalogs))
    for (const [key, text] of Object.entries(catalogs.en))
      assert.deepEqual(names(catalog[key]), names(text), `${language}: ${key}`);
});

test("no translation is empty or padded with spaces", () => {
  for (const [language, catalog] of Object.entries(catalogs))
    for (const [key, text] of Object.entries(catalog)) {
      assert.ok(text.length, `${language}: ${key}`);
      assert.equal(text, text.trim(), `${language}: ${key}`);
    }
});

test("an unknown language falls back to English and an unknown key to itself", () => {
  const key = Object.keys(catalogs.en)[0];
  assert.equal(translator("xx")(key), catalogs.en[key]);
  assert.equal(translator("fr")("missing.key"), "missing.key");
});
