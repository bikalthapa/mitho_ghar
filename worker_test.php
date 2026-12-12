<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>Test Cloudflare Worker - Send Mission</title>
  <style>
    body {
      font-family: system-ui, -apple-system, Arial, sans-serif;
      max-width: 780px;
      margin: 2rem auto;
      padding: 0 1rem;
      line-height: 1.5;
      color: #1f2937;
    }
    label {
      display: block;
      margin-top: 0.85rem;
      font-weight: 600;
    }
    input, select, button {
      margin-top: 0.3rem;
      padding: 0.55rem 0.7rem;
      font-size: 1rem;
      border: 1px solid #cbd5e1;
      border-radius: 6px;
    }
    input, select {
      width: 100%;
      box-sizing: border-box;
    }
    .row {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 0.75rem;
    }
    button {
      cursor: pointer;
      margin-top: 1.1rem;
      background: #2563eb;
      color: #ffffff;
      border: none;
      font-weight: 600;
    }
    button:hover {
      background: #1d4ed8;
    }
    pre {
      background: #f8fafc;
      border: 1px solid #e2e8f0;
      padding: 1rem;
      border-radius: 6px;
      overflow-x: auto;
      white-space: pre-wrap;
      word-break: break-word;
    }
    .hint {
      font-size: 0.9rem;
      color: #475569;
      margin-top: 0.25rem;
    }
  </style>
</head>
<body>
  <h1>Test Cloudflare Worker (Send Mission)</h1>
  <p class="hint">Page Origin: <code id="pageOrigin"></code></p>

  <label for="workerUrl">Worker Base URL</label>
  <input
    id="workerUrl"
    type="url"
    placeholder="https://your-worker.your-subdomain.workers.dev"
    required
  />

  <label for="bridgeSecret">X-Bridge-Secret</label>
  <input
    id="bridgeSecret"
    type="password"
    placeholder="Enter BRIDGE_SECRET"
  />

  <div class="row">
    <div>
      <label for="method">HTTP Method</label>
      <select id="method">
        <option value="POST" selected>POST</option>
        <option value="GET">GET</option>
      </select>
    </div>
    <div>
      <label for="endpointPath">Endpoint Path</label>
      <input
        id="endpointPath"
        type="text"
        value="/internal/enqueue"
      />
    </div>
  </div>

  <div id="missionFields">
    <label for="orderId">Order ID (required, max 64 chars)</label>
    <input
      id="orderId"
      type="text"
      placeholder="ORD-1001"
      maxlength="64"
    />

    <div class="row">
      <div>
        <label for="orderNumber">Order Number (optional)</label>
        <input
          id="orderNumber"
          type="text"
          placeholder="1001"
        />
      </div>
      <div>
        <label for="tableNumber">Table Number (required, integer >= 1)</label>
        <input
          id="tableNumber"
          type="number"
          min="1"
          step="1"
          value="1"
        />
      </div>
    </div>
  </div>

  <button id="testBtn" type="button">Send Mission</button>

  <h2>Result</h2>
  <pre id="output">Fill in the mission details and click "Send Mission".</pre>

  <script>
    const originEl = document.getElementById('pageOrigin');
    const outputEl = document.getElementById('output');
    const testBtn = document.getElementById('testBtn');
    const methodEl = document.getElementById('method');
    const pathEl = document.getElementById('endpointPath');
    const missionFieldsEl = document.getElementById('missionFields');

    originEl.textContent = window.location.origin || 'null (file://)';

    function syncMissionFieldsVisibility() {
      const isPostEnqueue = methodEl.value === 'POST' && pathEl.value.trim() === '/internal/enqueue';
      missionFieldsEl.style.display = isPostEnqueue ? 'block' : 'none';
      testBtn.textContent = isPostEnqueue ? 'Send Mission' : 'Send Test Request';
    }

    methodEl.addEventListener('change', syncMissionFieldsVisibility);
    pathEl.addEventListener('input', syncMissionFieldsVisibility);
    syncMissionFieldsVisibility();

    testBtn.addEventListener('click', async () => {
      const baseUrl = document.getElementById('workerUrl').value.trim().replace(/\/+$/, '');
      let path = pathEl.value.trim();
      const method = methodEl.value;
      const secret = document.getElementById('bridgeSecret').value.trim();

      if (!baseUrl) {
        outputEl.textContent = 'FAIL: Please enter a Worker Base URL.';
        return;
      }

      if (!path.startsWith('/')) {
        path = '/' + path;
      }

      const targetUrl = `${baseUrl}${path}`;
      const headers = { 'Accept': 'application/json' };
      if (secret) {
        headers['X-Bridge-Secret'] = secret;
      }

      const fetchOptions = { method, headers };

      if (method === 'POST') {
        const orderId = document.getElementById('orderId').value.trim();
        const orderNumber = document.getElementById('orderNumber').value.trim();
        const tableNumber = Number.parseInt(document.getElementById('tableNumber').value, 10);

        if (!orderId) {
          outputEl.textContent = 'FAIL: Order ID is required.';
          return;
        }
        if (!Number.isInteger(tableNumber) || tableNumber < 1) {
          outputEl.textContent = 'FAIL: Table Number must be an integer greater than or equal to 1.';
          return;
        }

        headers['Content-Type'] = 'application/json';
        fetchOptions.body = JSON.stringify({
          order_id: orderId,
          order_number: orderNumber,
          table_number: tableNumber,
        });
      }

      outputEl.textContent = `Sending ${method} to ${targetUrl} from ${originEl.textContent} ...`;

      try {
        const res = await fetch(targetUrl, fetchOptions);

        const rawText = await res.text();
        let formattedBody = rawText;
        try {
          formattedBody = JSON.stringify(JSON.parse(rawText), null, 2);
        } catch (_) {
          // Keep raw text when response is not valid JSON
        }

        const allowOrigin = res.headers.get('access-control-allow-origin') || '(missing)';
        outputEl.textContent =
          `HTTP Status: ${res.status} ${res.statusText}\n` +
          `Access-Control-Allow-Origin: ${allowOrigin}\n\n` +
          `${formattedBody}`;
      } catch (err) {
        outputEl.textContent =
          `FAIL: fetch() threw an error.\n` +
          `Origin: ${originEl.textContent}\n` +
          `Target: ${targetUrl}\n` +
          `Error: ${err.name}: ${err.message}\n\n` +
          `Check DevTools -> Console and Network tabs for CORS, DNS, or SSL details.`;
      }
    });
  </script>
</body>
</html>