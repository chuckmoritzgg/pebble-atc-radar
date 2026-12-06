// messaging.js — one AppMessage at a time, with a few retries, so weather and
// map updates never collide.
var queue = [];
var busy = false;

function pump() {
  if (busy || queue.length === 0) return;
  busy = true;
  var item = queue[0];
  Pebble.sendAppMessage(item.dict, function() {
    queue.shift();
    busy = false;
    pump();
  }, function(e) {
    item.tries++;
    busy = false;
    console.log('AppMessage failed (' + item.tries + '): ' + JSON.stringify(e && e.error));
    if (item.tries >= 3) queue.shift();
    setTimeout(pump, 1000);
  });
}

function send(dict) {
  queue.push({ dict: dict, tries: 0 });
  pump();
}

module.exports = { send: send };
