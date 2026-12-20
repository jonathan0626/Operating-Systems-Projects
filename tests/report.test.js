// Run the self-contained report script against data from its actual SVG.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const page = fs.readFileSync("build/example/scheduler.html", "utf8");
const controls = {};
for (const [, id] of page.matchAll(/ id="([^"]+)"/g)) controls[id] = {};
const bars = Array.from(page.matchAll(/<rect ([^>]*data-round[^>]*)><title>(.*?)<\/title>/g),
  ([, attrs, title]) => ({
    dataset: Object.fromEntries(Array.from(attrs.matchAll(/data-(\w+)="([^"]+)"/g),
      ([, key, value]) => [key, value])),
    classList: {add() {}, remove() {}},
    setAttribute() {},
    querySelector() { return {textContent: title}; },
    focus() { this.onfocus(); },
  }));
assert.equal(bars.length, 18);
const document = {
  getElementById: key => controls[key],
  querySelector: () => ({setAttribute() {}}),
  querySelectorAll: () => bars,
};
vm.runInNewContext(page.match(/<script>([\s\S]*?)<\/script>/)[1], {document});
for (const bar of bars) {
  bar.onclick();
  const row = bar.dataset;
  assert.equal(controls.elapsed.textContent, ((row.end-row.start)/1e6).toFixed(3)+" ms");
  assert.equal(controls.used.textContent, (row.used/1e6).toFixed(3)+" ms");
  assert.ok(controls.worker.textContent.includes("T"+row.worker));
}
controls.next.onclick();
assert.equal(controls.policy.textContent,"NORMAL");
controls.back.onclick();
assert.equal(controls.policy.textContent,"FIFO · priority 20");
bars[17].onkeydown({key:"ArrowRight",preventDefault() {}});
assert.equal(controls.worker.textContent,"T0 · Round 1");
console.log("Report controls and all 18 interval readouts passed.");
