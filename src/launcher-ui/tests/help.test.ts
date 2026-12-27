import assert from "node:assert/strict";
import test from "node:test";
import { articles, initialHelpState, instruction, searchHelp } from "../src/helpModel";

test("every help article has its own identifier", () => {
  assert.equal(new Set(articles.map((article) => article.id)).size, articles.length);
});

test("every help article has a title and a body in English", () => {
  for (const article of articles) {
    const text = instruction(article, "en");
    assert.ok(text.title, article.id);
    assert.ok(text.intro || text.steps.length || text.note, article.id);
  }
});

test("help search ignores case and extra spaces", () => {
  const found = (query: string) =>
    searchHelp({ ...initialHelpState, query }).map((article) => article.id);
  assert.ok(found("reload").length);
  assert.deepEqual(found("  RELOAD  "), found("reload"));
  assert.deepEqual(found("no such words anywhere"), []);
});
