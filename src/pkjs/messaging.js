// messaging.js — one AppMessage at a time, with a few retries, so weather,
// map and traffic updates never collide. A message the phone app never
// answers for is given up after 10 s, so it cannot block the queue.
var queue = [];
var busy = false;
var SEND_TIMEOUT_MS = 10000;

function pump() {
  if (busy || queue.length === 0) return;
  busy = true;
  var item = queue[0];
  var settled = false;
  function settle(ok, err) {
    if (settled) return;
    settled = true;
    clearTimeout(timer);
    busy = false;
    if (ok) {
      queue.shift();
      pump();
      return;
    }
    item.tries++;
    console.log('AppMessage failed (' + item.tries + '): ' + err);
    if (item.tries >= 3) {
      queue.shift();
      if (item.onFail) item.onFail();
    }
    setTimeout(pump, 1000);
  }
  var timer = setTimeout(function() { settle(false, 'no answer'); }, SEND_TIMEOUT_MS);
  try {
    Pebble.sendAppMessage(item.dict, function() { settle(true); },
      function(e) { settle(false, JSON.stringify(e && e.error)); });
  } catch (e) {
    settle(false, e.message);
  }
}

// onFail (optional) runs when the message is given up.
function send(dict, onFail) {
  queue.push({ dict: dict, tries: 0, onFail: onFail });
  pump();
}

module.exports = { send: send };
