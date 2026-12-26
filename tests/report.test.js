// Run the self-contained report script against data from its actual SVG.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const page = fs.readFileSync("build/example/scheduler.html", "utf8");
const controls = {};
for (const [, id] of page.matchAll(/ id="([^"]+)"/g)) controls[id] = {};
controls.chart.getBoundingClientRect = () => ({left:0,right:320});
controls.chart.scrollLeft = 0;
const bars = Array.from(page.matchAll(/<rect ([^>]*data-round[^>]*)><title>(.*?)<\/title>/g),
  ([, attrs, title]) => ({
    dataset: Object.fromEntries(Array.from(attrs.matchAll(/data-(\w+)="([^"]+)"/g),
      ([, key, value]) => [key, value])),
    classList: {add() {}, remove() {}},
    attrs: {},
    setAttribute(name, value) { this.attrs[name] = value; },
    getBoundingClientRect() { return {left:420,right:460}; },
    querySelector() { return {textContent: title}; },
    focus() { this.onfocus(); },
  }));
assert.equal(bars.length, 18);
const document = {
  getElementById: key => controls[key],
  querySelector: () => ({setAttribute() {}, getAttribute() {return "542";}, classList:{toggle() {}}}),
  querySelectorAll: () => bars,
};
const matchMedia = () => ({matches:false,addEventListener() {}});
vm.runInNewContext(page.match(/<script>([\s\S]*?)<\/script>/)[1], {document, matchMedia});
for (const bar of bars) {
  bar.onclick();
  const row = bar.dataset;
  assert.equal(controls.elapsed.textContent, ((row.end-row.start)/1e6).toFixed(3)+" ms");
  assert.equal(controls.used.textContent, (row.used/1e6).toFixed(3)+" ms");
  assert.ok(controls.worker.textContent.includes("T"+row.worker));
  assert.equal(bars.filter(b=>b.attrs.tabindex === "0").length, 1);
  assert.equal(bar.attrs["aria-pressed"], "true");
  assert.ok(controls.position.textContent.startsWith("Run "+row.run+" · CPU "+row.cpu));
  assert.equal(row.run, bars.indexOf(bar)<9 ? "1" : "2");
}
assert.ok(controls.chart.scrollLeft > 0);
controls.next.onclick();
assert.equal(controls.policy.textContent,"NORMAL");
controls.back.onclick();
assert.equal(controls.policy.textContent,"FIFO · priority 20");
bars[17].onkeydown({key:"ArrowRight",preventDefault() {}});
assert.equal(controls.worker.textContent,"T0 · Round 1");
const key = (i, key) => bars[i].onkeydown({key,preventDefault() {}});
key(0,"ArrowUp");
assert.equal(controls.worker.textContent,"T2 · Round 1");
key(15,"Home");
assert.equal(bars[0].attrs.tabindex,"0");
key(0,"ArrowDown");
assert.equal(bars[3].attrs.tabindex,"0");
key(3,"End");
assert.equal(bars[17].attrs.tabindex,"0");
// Switch order without moving the selection. T2 round 3 precedes T1 round 1.
controls.chronological.checked = true;
controls.chronological.onchange();
assert.equal(bars[17].attrs.tabindex,"0");
assert.match(controls.position.textContent, /12 \/ 18$/);
controls.next.onclick();
assert.equal(bars[12].attrs.tabindex,"0");
key(12,"ArrowLeft");
assert.equal(bars[17].attrs.tabindex,"0");
key(17,"ArrowUp");
assert.equal(bars[14].attrs.tabindex,"0");
key(14,"End");
assert.equal(bars[11].attrs.tabindex,"0");
controls.next.onclick();
// Never interleave two runs, even though run 2 has the smaller first timestamp.
for (const i of [0,6,3,1,7,4,2,8,5,15,16,17,12,13,14,9,10,11]) {
  assert.equal(bars[i].attrs.tabindex,"0");
  key(i,"ArrowRight");
}
controls.back.onclick();
assert.equal(bars[11].attrs.tabindex,"0");
controls.chronological.checked = false;
controls.chronological.onchange();
assert.match(controls.position.textContent, /12 \/ 18$/);
// The two readings round to the same Number. Subtract before formatting.
Object.assign(bars[17].dataset, {start:"9007199254740992", end:"9007199254740993", used:"3500"});
bars[17].onclick();
assert.equal(controls.elapsed.textContent,"1 ns");
assert.equal(controls.used.textContent,"3.500 µs");
controls.exact.checked = true;
controls.exact.onchange();
assert.equal(controls.start.textContent,"9007199254740992 ns");
assert.equal(controls.used.textContent,"3500 ns");
assert.equal(controls.elapsed.textContent,"1 ns");
console.log("All 18 readouts, worker and chronological navigation and exact nanoseconds passed.");
