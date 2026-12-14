// Exercise the embedded page without a network or browser.
const fs = require('node:fs'), vm = require('node:vm'), assert = require('node:assert/strict');
const html = fs.readFileSync(__dirname + '/../main/index.html', 'utf8');
const cards = [], state = {};
const document = {
  querySelector: name => name === '#status' ? state : {append: el => cards.push(el)},
  createElement: () => ({querySelector(name){return this[name] = {}}})
};
let socket, pulse, time = 0;
class WebSocket {
  constructor(url){assert.equal(url, 'ws://192.168.4.1/live'); socket = this; this.readyState = 1}
  send(value){assert.equal(value, '?')}
  close(){this.onclose()}
}
vm.runInNewContext(html.split('<script>')[1].split('</script>')[0], {
  document, WebSocket, location:{host:'192.168.4.1'}, Date:{now:()=>time},
  setInterval:fn=>{pulse=fn}, setTimeout:()=>{}, clearInterval:()=>{}
});
socket.onopen();
socket.onmessage({data:'mem=100\n1 controller\n12000 display\n-1 \n0 <img>\n0 P1\n0 mode=RO\n-1 \n-1 \n-1 \n-1 \n-1 \n0 12 S000005A0'});
assert.equal(cards[0].pre.textContent, 'mem=100');
assert.equal(cards[1].pre.textContent, 'controller');
assert.equal(cards[2].small.className, 'old');
assert.equal(cards[3].pre.textContent, 'Waiting');
assert.equal(cards[4].pre.textContent, '<img>');
assert.equal(cards[5].pre.textContent, 'P1');
assert.equal(cards[6].pre.textContent, 'mode=RO');
assert.ok(cards[12].pre.textContent.includes('S000005A0'));
time=1000;
const sample='mem=100\n1 controller\n12000 display\n-1 \n0 <img>\n0 P1\n0 mode=RO\n-1 \n-1 \n-1 \n-1 \n0 g=10 mode=RW\n0 19 S000005A0';
socket.onmessage({data:sample});
time=2000;
socket.onmessage({data:sample.replace('19 S','27 S')});
assert.equal(cards[11].pre.textContent,'g=10 mode=RW');
assert.ok(cards[12].pre.textContent.includes('8 fps'));
time = 6000;
pulse();
assert.equal(state.textContent, 'Disconnected');
assert.ok(cards.every(c=>c.pre.textContent==='Waiting'));
