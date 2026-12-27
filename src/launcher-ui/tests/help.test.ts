import assert from "node:assert/strict";
import test from "node:test";
import { articles, initialHelpState, instruction, searchHelp } from "../src/helpModel";

test("every help article has its own identifier", () => {
  assert.equal(new Set(articles.map((article) => article.id)).size, articles.length);
});
