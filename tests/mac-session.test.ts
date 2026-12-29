import test from "node:test";
import assert from "node:assert/strict";
import { MacSession } from "../src/copilot/mac-server.js";
test("Mac frames expire and each action consumes one observation", () => {
  let now = 0;
  const calls: string[][] = [];
  const session = new MacSession(args => {
    calls.push(args);
    return "game\n/9j/test";
  }, () => now);
  const observe = () => JSON.parse(session.observe().content[0].text!).token;
  const first = observe();
  const second = observe();
  const act = (token: string) => session.act(token, "hover", 0.4, 0.5);
  assert.throws(() => act(first));
  act(second);
  assert.deepEqual(calls[2], ["hover","game","0.4","0.5"]);
  assert.throws(() => act(second));
  const third = observe();
  now = 30001;
  assert.throws(() => act(third));
  assert.equal(calls.length, 4);
});
