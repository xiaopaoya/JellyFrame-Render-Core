const port = Number(process.argv[2]);
const url = process.argv[3];

const sleep = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));

async function main() {
  let targets;
  for (let attempt = 0; attempt < 50; attempt += 1) {
    try {
      const response = await fetch(`http://127.0.0.1:${port}/json/list`);
      targets = await response.json();
      break;
    } catch {
      await sleep(100);
    }
  }
  const target = targets?.find((entry) => entry.type === "page");
  if (!target) throw new Error("Edge did not expose a page target through CDP");

  const socket = new WebSocket(target.webSocketDebuggerUrl);
  const pending = new Map();
  let nextId = 0;
  let loadResolve;
  const pageLoaded = new Promise((resolve) => { loadResolve = resolve; });
  socket.addEventListener("message", (event) => {
    const message = JSON.parse(event.data);
    if (message.method === "Page.loadEventFired") loadResolve();
    if (message.id && pending.has(message.id)) {
      const { resolve, reject } = pending.get(message.id);
      pending.delete(message.id);
      if (message.error) reject(new Error(message.error.message));
      else resolve(message.result);
    }
  });
  await new Promise((resolve, reject) => {
    socket.addEventListener("open", resolve, { once: true });
    socket.addEventListener("error", reject, { once: true });
  });

  const command = (method, params = {}) => new Promise((resolve, reject) => {
    const id = ++nextId;
    pending.set(id, { resolve, reject });
    socket.send(JSON.stringify({ id, method, params }));
  });
  const evaluate = async (expression) => {
    const result = await command("Runtime.evaluate", {
      expression,
      returnByValue: true,
      awaitPromise: true
    });
    if (result.exceptionDetails) {
      throw new Error(result.exceptionDetails.text || "Page evaluation failed");
    }
    return result.result.value;
  };

  await command("Page.enable");
  await command("Runtime.enable");
  await command("Page.navigate", { url });
  await pageLoaded;

  const beforeMutation = await evaluate("window.captureCounterState()");
  const beforeResult = await command("DOMSnapshot.captureSnapshot", {
    computedStyles: [],
    includePaintOrder: false,
    includeDOMRects: false
  });
  const afterMutation = await evaluate("window.applyCounterMutation()");
  const afterResult = await command("DOMSnapshot.captureSnapshot", {
    computedStyles: [],
    includePaintOrder: false,
    includeDOMRects: false
  });

  process.stdout.write(JSON.stringify({
    beforeMutation,
    afterMutation,
    beforeSnapshot: { ...beforeResult.documents[0], strings: beforeResult.strings },
    afterSnapshot: { ...afterResult.documents[0], strings: afterResult.strings }
  }));
  socket.close();
}

main().catch((error) => {
  process.stderr.write(`${error.stack || error}\n`);
  process.exitCode = 1;
});
