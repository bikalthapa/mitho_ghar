<?php

session_set_cookie_params([
    'httponly' => true,
    'secure' => !empty($_SERVER['HTTPS']) && $_SERVER['HTTPS'] !== 'off',
    'samesite' => 'Lax',
]);
session_start();

require_once __DIR__ . '/config/database.php';

$adminBridgeSecret = '';
if (isset($_SESSION['user']) && is_array($_SESSION['user']) &&
    in_array($_SESSION['user']['role'] ?? '', ['admin', 'staff'], true) &&
    defined('BRIDGE_SECRET')) {
    $adminBridgeSecret = BRIDGE_SECRET;
}

$adminBootstrap = [
    'botMode' => defined('BOT_MODE') ? BOT_MODE : 'direct',
    'workerUrl' => defined('WORKER_URL') ? rtrim(WORKER_URL, '/') : '',
    'bridgeSecret' => $adminBridgeSecret,
];
$adminBootstrapJson = json_encode(
    $adminBootstrap,
    JSON_HEX_TAG | JSON_HEX_APOS | JSON_HEX_AMP | JSON_HEX_QUOT
);
if ($adminBootstrapJson === false) {
    error_log('Could not encode the admin dashboard bootstrap settings.');
    http_response_code(500);
    exit('The dashboard could not be loaded.');
}

header('Cache-Control: no-store');
header('X-Content-Type-Options: nosniff');
?>
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#f6f4ef">
  <title>Admin dashboard · Mitho Ghar</title>
  <style>
    :root {
      --ink: #252820;
      --muted: #74776f;
      --line: #e7e8e1;
      --paper: #fff;
      --canvas: #f6f6f2;
      --accent: #b9573f;
      --accent-dark: #98452f;
      --green: #357455;
      --red: #b33d36;
      --radius: 14px;
      font-family: Inter, "Segoe UI", Arial, sans-serif;
      color: var(--ink);
      background: var(--canvas);
    }

    * { box-sizing: border-box; }
    body { margin: 0; min-height: 100vh; background: var(--canvas); }
    button, input, select, textarea { font: inherit; }
    button { cursor: pointer; }
    a { color: inherit; }
    [hidden] { display: none !important; }

    .login-wrap {
      display: grid;
      min-height: 100vh;
      place-items: center;
      padding: 24px;
      background: radial-gradient(circle at 20% 20%, #f5e3d6 0, transparent 35%), var(--canvas);
    }
    .login-card {
      width: min(100%, 410px);
      padding: 34px;
      border: 1px solid var(--line);
      border-radius: 20px;
      background: var(--paper);
      box-shadow: 0 20px 55px #25282012;
    }
    .brand-logo {
      display: block;
      width: 46px;
      height: 46px;
      border-radius: 15px;
      object-fit: contain;
      background: #fff;
    }
    .login-card h1 { margin: 20px 0 6px; font-size: 25px; }
    .login-card > p { margin: 0 0 25px; color: var(--muted); font-size: 14px; }

    .field { display: grid; gap: 7px; margin-bottom: 16px; }
    .field label { color: #555950; font-size: 13px; font-weight: 700; }
    .field input, .field select, .field textarea {
      width: 100%;
      min-height: 43px;
      padding: 10px 12px;
      border: 1px solid #dfe1d9;
      border-radius: 9px;
      outline: none;
      background: white;
      color: var(--ink);
    }
    .field textarea { min-height: 90px; resize: vertical; }
    .field input:focus, .field select:focus, .field textarea:focus { border-color: var(--accent); }
    .field-hint { color: var(--muted); font-size: 12px; }
    .checkbox-field { display: flex; align-items: center; gap: 9px; }
    .checkbox-field label { order: 2; }
    .checkbox-field input { width: 18px; min-height: 18px; }

    .primary-btn, .quiet-btn, .danger-btn {
      min-height: 38px;
      padding: 9px 13px;
      border: 0;
      border-radius: 9px;
      font-weight: 700;
    }
    .primary-btn { background: var(--accent); color: #fff; }
    .primary-btn:hover { background: var(--accent-dark); }
    .quiet-btn { border: 1px solid var(--line); background: white; color: var(--ink); }
    .danger-btn { background: #fff0ef; color: var(--red); }
    .login-card .primary-btn { width: 100%; margin-top: 6px; }
    .topbar {
      position: sticky;
      z-index: 3;
      top: 0;
      display: flex;
      min-height: 66px;
      align-items: center;
      justify-content: space-between;
      gap: 20px;
      padding: 0 28px;
      border-bottom: 1px solid var(--line);
      background: #ffffffed;
      backdrop-filter: blur(12px);
    }
    .top-brand { display: flex; align-items: center; gap: 11px; font-weight: 800; }
    .top-brand .brand-logo { width: 36px; height: 36px; border-radius: 11px; }
    .top-brand small { display: block; margin-top: 2px; color: var(--muted); font-size: 11px; font-weight: 500; }
    .top-actions { display: flex; align-items: center; gap: 14px; }
    .user-name { color: var(--muted); font-size: 13px; }
    .layout { display: grid; min-height: calc(100vh - 66px); grid-template-columns: 220px minmax(0, 1fr); }
    .sidebar { padding: 22px 14px; border-right: 1px solid var(--line); background: #fbfbf8; }
    .nav-label { padding: 4px 11px 12px; color: #96988f; font-size: 10px; font-weight: 800; letter-spacing: .12em; text-transform: uppercase; }
    .nav-btn {
      display: flex;
      width: 100%;
      align-items: center;
      gap: 11px;
      margin: 3px 0;
      padding: 11px;
      border: 0;
      border-radius: 9px;
      background: transparent;
      color: #61645b;
      text-align: left;
      font-size: 13px;
      font-weight: 650;
    }
    .nav-btn[hidden] { display: none; }
    .nav-btn:hover { background: #f1f0eb; }
    .nav-btn.active { background: #f7e9e3; color: var(--accent-dark); }
    .nav-icon { width: 18px; text-align: center; font-size: 16px; }
    main { min-width: 0; padding: 30px clamp(18px, 4vw, 48px) 50px; }
    .page-head { display: flex; align-items: center; justify-content: space-between; gap: 18px; margin-bottom: 23px; }
    .page-head h1 { margin: 0; font-size: clamp(23px, 3vw, 30px); letter-spacing: -.03em; }
    .page-head p { margin: 6px 0 0; color: var(--muted); font-size: 13px; }
    .stats { display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 14px; margin-bottom: 24px; }
    .stat-card, .panel {
      border: 1px solid var(--line);
      border-radius: var(--radius);
      background: var(--paper);
    }
    .stat-card { padding: 17px 18px; }
    .stat-label { color: var(--muted); font-size: 12px; font-weight: 650; }
    .stat-number { margin-top: 9px; font-size: 27px; font-weight: 800; letter-spacing: -.04em; }
    .panel { overflow: hidden; }
    .panel-head { display: flex; align-items: center; justify-content: space-between; gap: 12px; padding: 17px 19px; border-bottom: 1px solid var(--line); }
    .panel-head h2 { margin: 0; font-size: 15px; }
    .panel-head p { margin: 4px 0 0; color: var(--muted); font-size: 12px; }
    .bot-status-panel { margin-bottom: 20px; }
    .bot-status-details { display: flex; flex-wrap: wrap; justify-content: space-between; gap: 8px 18px; padding: 16px 19px; color: var(--muted); font-size: 12px; }
    .bot-status-details strong { color: var(--ink); font-size: 14px; }
    .table-wrap { overflow-x: auto; }
    table { width: 100%; border-collapse: collapse; text-align: left; }
    th, td { padding: 12px 15px; border-bottom: 1px solid #eff0eb; vertical-align: middle; }
    th { color: #777a71; font-size: 10px; font-weight: 800; letter-spacing: .08em; text-transform: uppercase; white-space: nowrap; }
    td { color: #41443d; font-size: 12px; }
    tr:last-child td { border-bottom: 0; }
    .row-title { color: var(--ink); font-weight: 750; }
    .subtle { display: block; margin-top: 4px; color: var(--muted); font-size: 11px; }
    .order-note { display: block; margin-top: 6px; color: #5f534d; font-size: 11px; white-space: pre-wrap; overflow-wrap: anywhere; }
    .order-note strong { color: var(--accent-dark); }
    .actions { display: flex; align-items: center; gap: 7px; white-space: nowrap; }
    .actions button { min-height: 31px; padding: 6px 9px; font-size: 11px; }
    .status-select { min-width: 112px; padding: 7px 8px; border: 1px solid var(--line); border-radius: 8px; background: white; color: var(--ink); font-size: 11px; }
    .pill { display: inline-flex; align-items: center; padding: 5px 8px; border-radius: 999px; background: #f0f1ec; color: #5b5e55; font-size: 10px; font-weight: 750; text-transform: capitalize; }
    .pill.good { background: #e9f4ed; color: var(--green); }
    .pill.off { background: #f4f0e7; color: #806b3e; }
    .empty { padding: 34px 18px; color: var(--muted); text-align: center; font-size: 13px; }
    .modal-backdrop { position: fixed; z-index: 10; inset: 0; display: grid; place-items: center; padding: 20px; background: #1e211cb8; }
    .modal-backdrop[hidden] { display: none; }
    .modal-card { width: min(100%, 520px); max-height: min(90vh, 760px); overflow: auto; padding: 22px; border-radius: 16px; background: white; box-shadow: 0 25px 90px #0003; }
    .qr-modal { box-sizing: border-box; width: min(100%, 480px); max-height: 94vh; padding: 12px; text-align: center; }
    .qr-modal .modal-head { margin-bottom: 8px; text-align: left; }
    .qr-modal .modal-head p { margin: 5px 0 0; color: var(--muted); font-size: 12px; }
    .qr-print-card { padding: 12px; border: 1px solid #e7ddd3; border-radius: 18px; background: #fffdf9; }
    .qr-brand { display: flex; align-items: center; justify-content: center; gap: 10px; text-align: left; }
    .qr-brand img { width: 40px; height: 40px; border-radius: 10px; object-fit: contain; background: white; }
    .qr-brand-copy strong { display: block; color: var(--ink); font-family: Georgia, serif; font-size: 20px; }
    .qr-brand-copy span { display: block; margin-top: 3px; color: var(--muted); font-size: 11px; letter-spacing: .12em; text-transform: uppercase; }
    .qr-divider { height: 1px; margin: 8px 0; background: #e9e1d9; }
    .qr-instruction { margin: 0 0 6px; color: var(--accent-dark); font-size: 12px; font-weight: 800; letter-spacing: .14em; text-transform: uppercase; }
    .qr-preview { display: grid; min-height: 0; place-items: center; margin: 4px 0 6px; padding: 6px; border: 1px solid var(--line); border-radius: 14px; background: #fbfbf8; }
    .qr-preview img { width: min(100%, 175px); height: auto; aspect-ratio: 1; background: white; image-rendering: pixelated; }
    .qr-error { color: var(--red); font-size: 13px; }
    .qr-label { margin-top: 4px; color: var(--ink); font-size: 14px; font-weight: 850; letter-spacing: .12em; }
    .qr-url { margin: 4px 0 6px; color: var(--muted); font-size: 10px; line-height: 1.4; overflow-wrap: anywhere; }
    .qr-footer { margin: 0; color: var(--muted); font-size: 9px; letter-spacing: .08em; }
    .qr-actions { display: flex; justify-content: center; gap: 9px; }
    .qr-actions a { display: inline-flex; align-items: center; text-decoration: none; }
    .modal-head { display: flex; align-items: center; justify-content: space-between; gap: 15px; margin-bottom: 20px; }
    .modal-head h2 { margin: 0; font-size: 19px; }
    .close-btn { width: 34px; height: 34px; border: 0; border-radius: 9px; background: #f1f1ed; font-size: 20px; }
    .modal-actions { display: flex; justify-content: flex-end; gap: 9px; margin-top: 22px; }
    .toast { position: fixed; z-index: 20; right: 22px; bottom: 22px; max-width: min(420px, calc(100vw - 44px)); padding: 12px 16px; border-radius: 10px; background: #292d26; color: white; box-shadow: 0 8px 30px #0002; font-size: 13px; }
    .toast.error { background: #9d332e; }
    .back-link { display: inline-block; margin-top: 18px; color: var(--muted); font-size: 12px; text-decoration: none; }
    .back-link:hover { color: var(--accent); }

    @media print {
      @page { margin: 12mm; }
      body > *:not(#qrModal) { display: none !important; }
      #qrModal { position: static; display: block !important; padding: 0; background: white; }
      #qrModal .qr-modal { width: 100%; max-height: none; overflow: visible; padding: 0; border: 0; box-shadow: none; }
      #qrModal .modal-head button, #qrModal .qr-actions { display: none; }
      #qrModal .qr-print-card { width: min(100%, 105mm); margin: 0 auto; padding: 9mm; border: 1px solid #c9b8a8; border-radius: 5mm; background: #fffdf9; break-inside: avoid; }
      #qrModal .qr-brand img { width: 18mm; height: 18mm; }
      #qrModal .qr-preview { min-height: 0; margin: 5mm auto; padding: 0; border: 0; background: white; }
      #qrModal .qr-preview img { width: 65mm; height: 65mm; max-width: 100%; }
      #qrModal .qr-url { font-size: 9pt; }
    }

    @media (max-width: 850px) {
      .layout { grid-template-columns: 180px minmax(0, 1fr); }
      .stats { grid-template-columns: repeat(2, minmax(0, 1fr)); }
    }
    @media (max-width: 620px) {
      .topbar { padding: 0 15px; }
      .user-name { display: none; }
      .layout { display: block; }
      .sidebar { display: flex; overflow-x: auto; gap: 5px; padding: 9px 12px; border-right: 0; border-bottom: 1px solid var(--line); }
      .nav-label { display: none; }
      .nav-btn { width: auto; flex: 0 0 auto; margin: 0; padding: 9px 10px; }
      .nav-btn .nav-icon { display: none; }
      main { padding: 22px 14px 40px; }
      .page-head { align-items: flex-start; }
      .stats { gap: 9px; }
      .stat-card { padding: 13px; }
      .stat-number { font-size: 23px; }
      .page-head .primary-btn { white-space: nowrap; }
    }
  </style>
</head>
<body>
  <section class="login-wrap" id="loginScreen">
    <form class="login-card" id="loginForm">
      <img class="brand-logo" src="assets/Images/logo.jpeg" alt="Mitho Ghar logo">
      <h1>Restaurant dashboard</h1>
      <p>Sign in with your Mitho Ghar administrator or staff account.</p>
      <div class="field">
        <label for="loginUsername">Username</label>
        <input id="loginUsername" name="username" autocomplete="username" required>
      </div>
      <div class="field">
        <label for="loginPassword">Password</label>
        <input id="loginPassword" name="password" type="password" autocomplete="current-password" required>
      </div>
      <button class="primary-btn" type="submit">Sign in</button>
      <a class="back-link" href="index.html">← Back to restaurant menu</a>
    </form>
  </section>

  <div id="dashboard" hidden>
    <header class="topbar">
      <div class="top-brand">
        <img class="brand-logo" src="assets/Images/logo.jpeg" alt="Mitho Ghar logo">
        <div>Mitho Ghar<small>Restaurant management</small></div>
      </div>
      <div class="top-actions">
        <span class="user-name" id="userName"></span>
        <button class="quiet-btn" id="logoutBtn" type="button">Sign out</button>
      </div>
    </header>
    <div class="layout">
      <aside class="sidebar" aria-label="Dashboard navigation">
        <div class="nav-label">Manage</div>
        <button class="nav-btn active" data-view="overview"><span class="nav-icon">⌂</span>Overview</button>
        <button class="nav-btn" data-view="orders"><span class="nav-icon">▤</span>Orders</button>
        <button class="nav-btn" data-view="menu_items"><span class="nav-icon">♨</span>Menu</button>
        <button class="nav-btn" data-view="categories"><span class="nav-icon">▦</span>Categories</button>
        <button class="nav-btn" data-view="dining_tables"><span class="nav-icon">▧</span>Tables</button>
        <button class="nav-btn" data-view="users"><span class="nav-icon">♙</span>Staff & admins</button>
      </aside>
      <main>
        <div class="page-head">
          <div>
            <h1 id="pageTitle">Overview</h1>
            <p id="pageDescription">A quick look at today's restaurant activity.</p>
          </div>
          <button class="primary-btn" id="addBtn" type="button" hidden>＋ Add</button>
        </div>
        <div id="content" aria-live="polite"></div>
      </main>
    </div>
  </div>

  <div class="modal-backdrop" id="modal" hidden>
    <section class="modal-card" role="dialog" aria-modal="true" aria-labelledby="modalTitle">
      <div class="modal-head">
        <h2 id="modalTitle">Add item</h2>
        <button class="close-btn" id="closeModalBtn" type="button" aria-label="Close">×</button>
      </div>
      <form id="editorForm">
        <div id="editorFields"></div>
        <div class="modal-actions">
          <button class="quiet-btn" id="cancelModalBtn" type="button">Cancel</button>
          <button class="primary-btn" type="submit">Save changes</button>
        </div>
      </form>
    </section>
  </div>
  <div class="modal-backdrop" id="qrModal" hidden>
    <section class="modal-card qr-modal" role="dialog" aria-modal="true" aria-labelledby="qrModalTitle">
      <div class="modal-head">
        <div>
          <h2 id="qrModalTitle">Table QR code</h2>
          <p>Branded table menu card</p>
        </div>
        <button class="close-btn" id="closeQrModal" type="button" aria-label="Close QR code">×</button>
      </div>
      <div class="qr-print-card">
        <div class="qr-brand">
          <img src="assets/Images/logo.jpeg" alt="">
          <div class="qr-brand-copy">
            <strong>Mitho Ghar</strong>
            <span>A taste of home</span>
          </div>
        </div>
        <div class="qr-divider"></div>
        <p class="qr-instruction">Scan to view our menu</p>
        <div class="qr-preview">
          <img id="qrImage" alt="Table menu QR code">
          <p class="qr-error" id="qrError" hidden>QR code could not be generated.</p>
        </div>
        <div class="qr-label" id="qrLabel"></div>
        <p class="qr-url" id="qrMenuUrl"></p>
        <p class="qr-footer">Freshly prepared · Made with care</p>
      </div>
      <div class="qr-actions">
        <a class="quiet-btn" id="downloadQr" href="#" download>Download SVG</a>
        <button class="primary-btn" id="printQr" type="button">Print QR</button>
      </div>
    </section>
  </div>
  <div class="toast" id="toast" hidden></div>

  <script>
    const SERVER_CONFIG = <?= $adminBootstrapJson ?>;
    const API_URL = "api/index.php";
    const viewInfo = {
      overview: ["Overview", "A quick look at restaurant activity."],
      orders: ["Orders", "Review orders and update their status."],
      menu_items: ["Menu", "Add dishes, update prices, or hide unavailable items."],
      categories: ["Categories", "Organize menu items into categories."],
      dining_tables: ["Tables", "View, print, or download a local QR code for each table. Open this dashboard from a phone-accessible host so the QR link works for customers."],
      users: ["Staff & admins", "Add staff accounts and manage administrator access."]
    };
    const statusOptions = ["pending", "preparing", "ready", "served", "cancelled"];
    let csrfToken = "";
    let currentUser = null;
    let currentView = "overview";
    let editResource = "";
    let editId = null;
    let toastTimer;
    let botStatusTimer = null;
    let botStatusRequestInFlight = false;
    let workerMissionPollTimer = null;
    let workerMissionSyncInFlight = false;
    let workerOrdersHaveReady = false;
    let lastWorkerMissionPollError = "";
    let botMode = SERVER_CONFIG.botMode;
    let workerBaseUrl = SERVER_CONFIG.workerUrl;
    let workerBridgeSecret = SERVER_CONFIG.bridgeSecret;

    const byId = id => document.getElementById(id);
    const escapeHtml = value => String(value ?? "").replace(/[&<>"']/g, char => ({
      "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;"
    })[char]);
    const money = value => "Rs. " + Number(value || 0).toLocaleString("en-IN", {
      minimumFractionDigits: 2, maximumFractionDigits: 2
    });

    async function api(resource, method = "GET", data = null, id = null, action = null) {
      const params = new URLSearchParams({ resource });
      if (id !== null) params.set("id", String(id));
      if (action) params.set("action", action);
      const headers = { Accept: "application/json" };
      const options = { method, headers, credentials: "same-origin" };
      if (data !== null) {
        if (data instanceof FormData) {
          options.body = data;
        } else {
          headers["Content-Type"] = "application/json";
          options.body = JSON.stringify(data);
        }
      }
      if (method !== "GET" && csrfToken) headers["X-CSRF-Token"] = csrfToken;

      const response = await fetch(`${API_URL}?${params}`, options);
      const responseBotMode = response.headers.get("X-Bot-Mode");
      if (responseBotMode === "direct" || responseBotMode === "bridge") {
        botMode = responseBotMode;
      }
      const responseWorkerUrl = response.headers.get("X-Worker-URL");
      if (responseWorkerUrl) workerBaseUrl = decodeURIComponent(responseWorkerUrl);

      let payload;
      try {
        payload = await response.json();
      } catch {
        throw new Error("The server returned an invalid response.");
      }
      if (!response.ok) {
        throw new Error(payload.error?.message || "The request could not be completed.");
      }
      return payload.data;
    }

    async function workerRequest(path, method = "GET", data = null) {
      if (botMode !== "bridge" || !workerBaseUrl) {
        throw new Error("Worker bridge settings are unavailable from the API.");
      }
      if (!workerBridgeSecret.trim()) {
        throw new Error("Worker bridge secret is missing from the admin PHP configuration.");
      }

      const headers = {
        Accept: "application/json",
        "X-Bridge-Secret": workerBridgeSecret.trim()
      };
      const options = { method, headers };
      if (data !== null) {
        headers["Content-Type"] = "application/json";
        options.body = JSON.stringify(data);
      }

      let response;
      try {
        response = await fetch(`${workerBaseUrl}${path}`, options);
      } catch (error) {
        throw new Error(`Could not connect to the Worker from this browser. Check Worker CORS and URL settings. ${error.message}`);
      }

      let payload;
      try {
        payload = await response.json();
      } catch {
        throw new Error(`Worker returned a non-JSON response (HTTP ${response.status}).`);
      }
      if (!response.ok || payload.ok !== true) {
        const detail = typeof payload.error === "string"
          ? payload.error
          : payload.error?.message || "Request rejected";
        throw new Error(`Worker HTTP ${response.status}: ${detail}`);
      }
      return payload;
    }

    async function syncCompletedWorkerMissions(silent = false) {
      if (workerMissionSyncInFlight) {
        if (!silent) notify("A Worker delivery sync is already running.");
        return 0;
      }

      workerMissionSyncInFlight = true;
      try {
        const result = await workerRequest("/internal/completed?limit=50");
        if (!Array.isArray(result.missions)) {
          throw new Error("Worker returned an invalid completed-missions response.");
        }
        if (result.missions.length === 0) {
          if (!silent) notify("No completed Worker deliveries need syncing.");
          return 0;
        }

        const missionIds = [];
        for (const mission of result.missions) {
          const orderId = Number(mission.order_id);
          if (typeof mission.id !== "string" || !mission.id ||
              mission.status !== "served" ||
              !Number.isSafeInteger(orderId) || orderId < 1) {
            throw new Error("Worker returned an invalid completed mission.");
          }
          await api("orders", "PATCH", { status: "served" }, orderId);
          missionIds.push(mission.id);
        }

        await workerRequest("/internal/ack", "POST", { ids: missionIds });
        if (!silent) {
          notify(`Synced ${missionIds.length} completed Worker delivery(s).`);
        }
        if (currentView === "orders") {
          await showView("orders");
        }
        return missionIds.length;
      } finally {
        workerMissionSyncInFlight = false;
      }
    }

    async function pollWorkerMissions() {
      if (!currentUser || document.hidden || botMode !== "bridge" ||
          !workerBridgeSecret.trim() || currentView !== "orders" ||
          !workerOrdersHaveReady) {
        return;
      }

      try {
        await syncCompletedWorkerMissions(true);
        lastWorkerMissionPollError = "";
      } catch (error) {
        const message = error instanceof Error ? error.message : String(error);
        if (message !== lastWorkerMissionPollError) {
          notify(`Automatic Worker delivery sync failed: ${message}`, true);
          lastWorkerMissionPollError = message;
        }
      }
    }

    function startWorkerMissionPolling() {
      if (botMode !== "bridge" || !workerBridgeSecret.trim() ||
          currentView !== "orders" || !workerOrdersHaveReady ||
          workerMissionPollTimer !== null) {
        return;
      }

      workerMissionPollTimer = setInterval(pollWorkerMissions, 15000);
      void pollWorkerMissions();
    }

    function stopWorkerMissionPolling() {
      if (workerMissionPollTimer !== null) {
        clearInterval(workerMissionPollTimer);
        workerMissionPollTimer = null;
      }
      workerOrdersHaveReady = false;
      lastWorkerMissionPollError = "";
    }

    function updateWorkerMissionPollingState(hasReadyOrder) {
      workerOrdersHaveReady = hasReadyOrder;
      if (workerOrdersHaveReady) {
        startWorkerMissionPolling();
      } else {
        stopWorkerMissionPolling();
      }
    }

    function notify(message, isError = false) {
      const toast = byId("toast");
      toast.textContent = message;
      toast.classList.toggle("error", isError);
      toast.hidden = false;
      clearTimeout(toastTimer);
      toastTimer = setTimeout(() => { toast.hidden = true; }, 3200);
    }

    function showLogin() {
      if (botStatusTimer !== null) {
        clearInterval(botStatusTimer);
        botStatusTimer = null;
      }
      stopWorkerMissionPolling();
      workerBridgeSecret = "";
      SERVER_CONFIG.bridgeSecret = "";
      byId("dashboard").hidden = true;
      byId("loginScreen").hidden = false;
    }

    function showDashboard(user) {
      currentUser = user;
      byId("loginScreen").hidden = true;
      byId("dashboard").hidden = false;
      byId("userName").textContent = user.name || user.username;
      document.querySelectorAll(".nav-btn").forEach(button => {
        button.hidden = user.role === "staff" && button.dataset.view !== "orders";
      });
    }

    async function checkSession() {
      try {
        const session = await api("auth");
        if (session.user && ["admin", "staff"].includes(session.user.role)) {
          csrfToken = session.csrf_token || "";
          showDashboard(session.user);
          const view = getViewFromUrl();
          updateViewUrl(view, true);
          await showView(view);
          return;
        }
        if (session.user) {
          csrfToken = session.csrf_token || "";
          await api("auth", "POST", {}, null, "logout");
          csrfToken = "";
        }
      } catch (error) {
        notify(error.message, true);
      }
      showLogin();
    }

    byId("loginForm").addEventListener("submit", async event => {
      event.preventDefault();
      const form = new FormData(event.currentTarget);
      try {
        const result = await api("auth", "POST", {
          username: form.get("username"),
          password: form.get("password")
        });
        if (!["admin", "staff"].includes(result.user.role)) {
          csrfToken = result.csrf_token;
          await api("auth", "POST", {}, null, "logout");
          csrfToken = "";
          throw new Error("This dashboard is for administrator or staff accounts.");
        }
        csrfToken = result.csrf_token;
        if (SERVER_CONFIG.botMode === "bridge" && !workerBridgeSecret) {
          window.location.reload();
          return;
        }
        showDashboard(result.user);
        const view = getViewFromUrl();
        updateViewUrl(view, true);
        await showView(view);
      } catch (error) {
        notify(error.message, true);
      }
    });

    byId("logoutBtn").addEventListener("click", async () => {
      try {
        await api("auth", "POST", {}, null, "logout");
        csrfToken = "";
        currentUser = null;
        showLogin();
        byId("loginForm").reset();
      } catch (error) {
        notify(error.message, true);
      }
    });

    document.querySelectorAll(".nav-btn").forEach(button => {
      button.addEventListener("click", () => showView(button.dataset.view, true));
    });

    function getViewFromUrl() {
      if (currentUser && currentUser.role === "staff") {
        return "orders";
      }
      const requestedView = new URLSearchParams(window.location.search).get("view");
      return Object.prototype.hasOwnProperty.call(viewInfo, requestedView)
        ? requestedView
        : "overview";
    }

    function updateViewUrl(view, replace = false) {
      const url = new URL(window.location.href);
      if (view === "overview") {
        url.searchParams.delete("view");
      } else {
        url.searchParams.set("view", view);
      }
      if (url.href === window.location.href) return;

      const method = replace ? "replaceState" : "pushState";
      window.history[method]({ view }, "", url);
    }

    async function showView(view, updateUrl = false) {
      if (currentUser && currentUser.role === "staff" && view !== "orders") {
        view = "orders";
        updateUrl = true;
      }
      if (!Object.prototype.hasOwnProperty.call(viewInfo, view)) {
        view = "overview";
      }
      if (updateUrl) updateViewUrl(view);
      if (view !== "orders") {
        stopWorkerMissionPolling();
      }
      if (botStatusTimer !== null) {
        clearInterval(botStatusTimer);
        botStatusTimer = null;
      }
      currentView = view;
      document.querySelectorAll(".nav-btn").forEach(button => {
        button.classList.toggle("active", button.dataset.view === view);
      });
      byId("pageTitle").textContent = viewInfo[view][0];
      byId("pageDescription").textContent = viewInfo[view][1];
      byId("addBtn").hidden = !["menu_items", "categories", "dining_tables", "users"].includes(view);
      byId("addBtn").textContent = `＋ Add ${view === "menu_items" ? "dish" : view === "dining_tables" ? "table" : view === "users" ? "user" : "category"}`;
      byId("content").innerHTML = '<div class="panel"><div class="empty">Loading…</div></div>';

      try {
        if (view === "overview") {
          await renderOverview();
          if (currentView === "overview" && botStatusTimer === null) {
            botStatusTimer = setInterval(refreshBotStatus, 10000);
          }
        } else if (view === "orders") {
          renderOrders(await api("orders"));
        } else if (view === "menu_items") {
          const [items, categories] = await Promise.all([api("menu_items"), api("categories")]);
          renderMenu(items, categories);
        } else if (view === "categories") {
          renderCategories(await api("categories"));
        } else if (view === "dining_tables") {
          renderTables(await api("dining_tables"));
        } else if (view === "users") {
          renderUsers(await api("users"));
        }
      } catch (error) {
        byId("content").innerHTML = `<div class="panel"><div class="empty">${escapeHtml(error.message)}</div></div>`;
      }
    }

    window.addEventListener("popstate", () => {
      if (currentUser) {
        const view = getViewFromUrl();
        updateViewUrl(view, true);
        showView(view);
      }
    });

    document.addEventListener("visibilitychange", () => {
      if (!document.hidden) void pollWorkerMissions();
    });

    async function renderOverview() {
      const [orders, items, categories, tables, botStatus] = await Promise.all([
        api("orders"), api("menu_items"), api("categories"), api("dining_tables"),
        api("bot_status").catch(error => ({ error: error.message }))
      ]);
      const pending = orders.filter(order => order.status === "pending").length;
      const cards = [
        ["Orders", orders.length],
        ["Needs attention", pending],
        ["Menu items", items.length],
        ["Categories", categories.length]
      ];
      const recent = orders.slice(0, 6);
      byId("content").innerHTML = `
        <section class="stats">
          ${cards.map(([label, count]) => `<article class="stat-card"><div class="stat-label">${label}</div><div class="stat-number">${count}</div></article>`).join("")}
        </section>
        <section class="panel bot-status-panel" aria-live="polite">
          <div class="panel-head"><div><h2>Delivery bot</h2><p>Connection is based on the bot's most recent server heartbeat.</p></div><span class="pill off" id="botStatusBadge">Checking…</span></div>
          <div class="bot-status-details"><strong id="botStatusText">Checking bot status…</strong><span id="botLastSeen">Waiting for status</span></div>
        </section>
        <section class="panel">
          <div class="panel-head"><div><h2>Recent orders</h2><p>${tables.length} dining tables configured</p></div><button class="quiet-btn" data-go-orders type="button">View all</button></div>
          ${recent.length ? orderTable(recent, false) : '<div class="empty">No orders yet. New customer orders will show here.</div>'}
        </section>`;
      renderBotStatus(botStatus);
      byId("content").querySelector("[data-go-orders]").addEventListener("click", () => showView("orders", true));
      bindOrderStatusActions(false);
    }

    function renderBotStatus(status) {
      const badge = byId("botStatusBadge");
      const statusText = byId("botStatusText");
      const lastSeen = byId("botLastSeen");
      if (!badge || !statusText || !lastSeen) return;

      badge.classList.remove("good", "off");
      if (status.error) {
        badge.classList.add("off");
        badge.textContent = "Unavailable";
        statusText.textContent = "Could not check bot status.";
        lastSeen.textContent = status.error;
        return;
      }

      if (status.connected) {
        badge.classList.add("good");
        badge.textContent = "Online";
        statusText.textContent = "Bot is connected to the API.";
      } else {
        badge.classList.add("off");
        badge.textContent = status.last_seen ? "Offline" : "Not seen yet";
        statusText.textContent = status.last_seen
          ? "No recent heartbeat received."
          : "The server has not received a bot heartbeat yet.";
      }

      if (!status.last_seen) {
        lastSeen.textContent = "Last heartbeat: never";
      } else if (Number.isFinite(Number(status.age_seconds))) {
        const age = Math.max(0, Number(status.age_seconds));
        lastSeen.textContent = age < 2
          ? "Last heartbeat: just now"
          : `Last heartbeat: ${age} seconds ago`;
      } else {
        lastSeen.textContent = "Last heartbeat time is unavailable.";
      }
    }

    async function refreshBotStatus() {
      if (botStatusRequestInFlight || currentView !== "overview") return;
      botStatusRequestInFlight = true;
      try {
        const status = await api("bot_status");
        if (currentView === "overview") renderBotStatus(status);
      } catch (error) {
        if (currentView === "overview") {
          renderBotStatus({ error: error.message });
        }
      } finally {
        botStatusRequestInFlight = false;
      }
    }

    function orderTable(orders, allowDelete, allowWorkerDispatch = allowDelete) {
      return `<div class="table-wrap"><table>
        <thead><tr><th>Order</th><th>Table</th><th>Items</th><th>Total</th><th>Status</th>${allowDelete ? "<th></th>" : ""}</tr></thead>
        <tbody>${orders.map(order => `
          <tr>
            <td><span class="row-title">${escapeHtml(order.order_number)}</span><span class="subtle">${escapeHtml(order.created_at || "")}</span>${order.notes ? `<span class="order-note"><strong>Note:</strong> ${escapeHtml(order.notes)}</span>` : ""}</td>
            <td>${escapeHtml(order.table_number || "—")}</td>
            <td>${(order.items || []).map(item => `${escapeHtml(item.quantity)} × ${escapeHtml(item.item_name)}`).join("<br>")}</td>
            <td>${money(order.total)}</td>
            <td>${statusControl(order, allowWorkerDispatch)}</td>
            ${allowDelete ? `<td><button class="danger-btn" data-delete-order="${Number(order.id)}" type="button">Delete</button></td>` : ""}
          </tr>`).join("")}</tbody>
      </table></div>`;
    }

    function statusControl(order, allowWorkerDispatch) {
      const tableNumber = /^T0[1-4]$/.test(order.table_number || "")
        ? Number(order.table_number.slice(1))
        : 0;
      const dispatchButton = allowWorkerDispatch && botMode === "bridge" &&
        order.status === "ready" && tableNumber > 0
        ? `<button class="quiet-btn" data-dispatch-order="${Number(order.id)}" type="button">Send to bot</button>`
        : "";
      return `<select class="status-select" data-order-status="${Number(order.id)}" aria-label="Status for ${escapeHtml(order.order_number)}">
        ${statusOptions.map(status => `<option value="${status}" ${status === order.status ? "selected" : ""}>${status}</option>`).join("")}
      </select>${dispatchButton}`;
    }

    function bindOrderStatusActions(allowDelete) {
      document.querySelectorAll("[data-order-status]").forEach(select => {
        select.addEventListener("change", async () => {
          if (select.value === "ready" && botMode === "bridge" && !workerBridgeSecret.trim()) {
            notify("Worker bridge secret is missing from the admin PHP configuration.", true);
            return;
          }
          try {
            const result = await api("orders", "PATCH", { status: select.value }, select.dataset.orderStatus);
            if (result.workerDispatch) {
              await workerRequest("/internal/enqueue", "POST", result.workerDispatch.payload);
            }
            updateWorkerMissionPollingState(
              [...document.querySelectorAll("[data-order-status]")]
                .some(orderStatus => orderStatus.value === "ready")
            );
            notify(result.workerDispatch
              ? "Order marked Ready and sent to the Worker."
              : "Order status updated.");
          } catch (error) {
            notify(error.message, true);
            showView(currentView);
          }
        });
      });
      document.querySelectorAll("[data-dispatch-order]").forEach(button => {
        button.addEventListener("click", async () => {
          try {
            const result = await api(
              "orders",
              "PATCH",
              { status: "ready" },
              button.dataset.dispatchOrder
            );
            if (!result.workerDispatch) {
              throw new Error("The API did not provide Worker dispatch details.");
            }
            await workerRequest("/internal/enqueue", "POST", result.workerDispatch.payload);
            notify("Order sent to the Worker.");
          } catch (error) {
            notify(error.message, true);
          }
        });
      });
      if (allowDelete) {
        document.querySelectorAll("[data-delete-order]").forEach(button => {
          button.addEventListener("click", async () => {
            if (!confirm("Delete this order? This cannot be undone.")) return;
            try {
              await api("orders", "DELETE", {}, button.dataset.deleteOrder);
              notify("Order deleted.");
              await showView(currentView);
            } catch (error) {
              notify(error.message, true);
            }
          });
        });
      }
    }

    function renderOrders(orders) {
      const isAdmin = currentUser.role === "admin";
      updateWorkerMissionPollingState(
        botMode === "bridge" && orders.some(order => order.status === "ready")
      );
      const bridgePanel = botMode === "bridge" ? `
        <section class="panel" style="margin-bottom:18px">
          <div class="panel-head">
            <div><h2>Worker bridge</h2><p>When an order is Ready, served deliveries sync every 15 seconds while the Orders page is open.</p></div>
            <button class="quiet-btn" id="syncWorkerMissions" type="button">Sync completed deliveries</button>
          </div>
        </section>` : "";
      byId("content").innerHTML = `${bridgePanel}<section class="panel">
        <div class="panel-head"><div><h2>All orders</h2><p>Change an order's status as it moves through the kitchen.</p></div></div>
        ${orders.length ? orderTable(orders, isAdmin, true) : '<div class="empty">No orders have been placed yet.</div>'}
      </section>`;
      if (botMode === "bridge") {
        byId("syncWorkerMissions").addEventListener("click", async () => {
          try {
            await syncCompletedWorkerMissions();
          } catch (error) {
            notify(error.message, true);
          }
        });
      }
      bindOrderStatusActions(isAdmin);
    }

    function renderMenu(items, categories) {
      window.currentCategories = categories;
      const rows = items.map(item => `<tr>
        <td><span class="row-title">${escapeHtml(item.name)}</span><span class="subtle">${escapeHtml(item.description || "")}</span></td>
        <td>${escapeHtml(item.category || "Uncategorized")}</td>
        <td>${money(item.price)}</td>
        <td><span class="pill ${Number(item.is_available) ? "good" : "off"}">${Number(item.is_available) ? "Available" : "Hidden"}</span></td>
        <td><div class="actions"><button class="quiet-btn" data-edit-resource="menu_items" data-edit-id="${Number(item.id)}" type="button">Edit</button><button class="danger-btn" data-delete-resource="menu_items" data-delete-id="${Number(item.id)}" type="button">Delete</button></div></td>
      </tr>`);
      renderResourceTable(["Dish", "Category", "Price", "Availability", ""], rows, "No menu items yet. Add your first dish.");
      bindResourceActions();
    }

    function renderCategories(categories) {
      const rows = categories.map(category => `<tr>
        <td><span class="row-title">${escapeHtml(category.name)}</span></td>
        <td><div class="actions"><button class="quiet-btn" data-edit-resource="categories" data-edit-id="${Number(category.id)}" type="button">Edit</button><button class="danger-btn" data-delete-resource="categories" data-delete-id="${Number(category.id)}" type="button">Delete</button></div></td>
      </tr>`);
      renderResourceTable(["Category", ""], rows, "No categories yet. Add a category to organize your menu.");
      bindResourceActions();
    }

    function renderTables(tables) {
      const rows = tables.map(table => `<tr>
        <td><span class="row-title">${escapeHtml(table.table_number)}</span></td>
        <td>${menuLinkCell(table.table_number)}</td>
        <td><div class="actions"><button class="quiet-btn" data-view-qr-table="${escapeHtml(table.table_number)}" type="button">View QR</button><button class="quiet-btn" data-edit-resource="dining_tables" data-edit-id="${Number(table.id)}" type="button">Edit</button><button class="danger-btn" data-delete-resource="dining_tables" data-delete-id="${Number(table.id)}" type="button">Delete</button></div></td>
      </tr>`);
      renderResourceTable(["Table number", "QR menu link", ""], rows, "No tables configured. Add a table to accept dine-in orders.");
      bindResourceActions();
    }

    function menuLinkCell(tableNumber) {
      const url = new URL("index.html", window.location.href);
      url.searchParams.set("table", tableNumber);
      const link = url.toString();
      return `<a href="${escapeHtml(link)}" target="_blank" rel="noopener">Open menu</a>
        <span class="subtle">${escapeHtml(link)}</span>
        <button class="quiet-btn" data-copy-menu-link="${escapeHtml(link)}" type="button">Copy link</button>`;
    }

    function qrEndpoint(tableNumber) {
      const url = new URL("api/qr.php", window.location.href);
      url.searchParams.set("table_number", tableNumber);
      return url.toString();
    }

    function renderUsers(users) {
      const rows = users.map(user => `<tr>
        <td><span class="row-title">${escapeHtml(user.name)}</span><span class="subtle">@${escapeHtml(user.username)}</span></td>
        <td><span class="pill ${user.role === "admin" ? "good" : ""}">${escapeHtml(user.role)}</span></td>
        <td>${escapeHtml(user.created_at || "")}</td>
        <td><div class="actions"><button class="quiet-btn" data-edit-resource="users" data-edit-id="${Number(user.id)}" type="button">Edit</button><button class="danger-btn" data-delete-resource="users" data-delete-id="${Number(user.id)}" type="button">Delete</button></div></td>
      </tr>`);
      renderResourceTable(["User", "Role", "Created", ""], rows, "No user accounts found.");
      bindResourceActions();
    }

    function renderResourceTable(headers, rows, emptyMessage) {
      byId("content").innerHTML = `<section class="panel">
        <div class="panel-head"><div><h2>${escapeHtml(viewInfo[currentView][0])}</h2><p>${rows.length} record${rows.length === 1 ? "" : "s"}</p></div></div>
        ${rows.length ? `<div class="table-wrap"><table><thead><tr>${headers.map(header => `<th>${header}</th>`).join("")}</tr></thead><tbody>${rows.join("")}</tbody></table></div>` : `<div class="empty">${escapeHtml(emptyMessage)}</div>`}
      </section>`;
    }

    const editorFields = {
      categories: [{ key: "name", label: "Category name", type: "text", required: true, maxLength: 100 }],
      dining_tables: [{ key: "table_number", label: "Table number", type: "text", required: true, maxLength: 20, placeholder: "T06" }],
      menu_items: [
        { key: "name", label: "Dish name", type: "text", required: true, maxLength: 150 },
        { key: "category_id", label: "Category", type: "category" },
        { key: "description", label: "Description", type: "textarea" },
        { key: "image_path", label: "Image URL or path", type: "text", maxLength: 255 },
        { key: "image_upload", label: "Upload image (optional)", type: "file", accept: "image/jpeg,image/png,image/gif,image/webp" },
        { key: "price", label: "Price (Rs.)", type: "number", required: true, min: 0, step: "0.01" },
        { key: "is_available", label: "Available to order", type: "checkbox" }
      ],
      users: [
        { key: "name", label: "Full name", type: "text", required: true, maxLength: 100 },
        { key: "username", label: "Username", type: "text", required: true, maxLength: 50 },
        { key: "role", label: "Account type", type: "role" },
        { key: "password", label: "Password", type: "password", required: true, minLength: 8 }
      ]
    };

    byId("addBtn").addEventListener("click", () => openEditor(currentView));

    async function openEditor(resource, record = null) {
      editResource = resource;
      editId = record ? Number(record.id) : null;
      byId("modalTitle").textContent = `${record ? "Edit" : "Add"} ${resource === "menu_items" ? "dish" : resource === "dining_tables" ? "table" : resource === "users" ? "user" : "category"}`;
      const holder = byId("editorFields");
      holder.replaceChildren();

      for (const field of editorFields[resource]) {
        const wrapper = document.createElement("div");
        wrapper.className = "field";
        const label = document.createElement("label");
        label.htmlFor = `field-${field.key}`;
        label.textContent = field.label;
        wrapper.appendChild(label);

        let input;
        if (field.type === "textarea") {
          input = document.createElement("textarea");
        } else if (field.type === "category" || field.type === "role") {
          input = document.createElement("select");
          const options = field.type === "category"
            ? [{ value: "", label: "No category" }, ...(window.currentCategories || []).map(item => ({ value: item.id, label: item.name }))]
            : [{ value: "staff", label: "Staff" }, { value: "admin", label: "Administrator" }];
          options.forEach(optionData => {
            const option = document.createElement("option");
            option.value = optionData.value;
            option.textContent = optionData.label;
            input.appendChild(option);
          });
        } else {
          input = document.createElement("input");
          input.type = field.type;
          if (field.accept) input.accept = field.accept;
        }

        input.id = `field-${field.key}`;
        input.name = field.key;
        if (field.required && !(field.key === "password" && record)) input.required = true;
        if (field.maxLength) input.maxLength = field.maxLength;
        if (field.minLength) input.minLength = field.minLength;
        if (field.min !== undefined) input.min = field.min;
        if (field.step) input.step = field.step;
        if (field.placeholder) input.placeholder = field.placeholder;
        if (field.type === "checkbox") {
          input.checked = record ? Number(record.is_available) === 1 : true;
          wrapper.classList.add("checkbox-field");
        } else if (record && record[field.key] !== null && record[field.key] !== undefined) {
          input.value = record[field.key];
        }
        if (field.key === "password" && record) {
          input.required = false;
          const hint = document.createElement("span");
          hint.className = "field-hint";
          hint.textContent = "Leave blank to keep the current password.";
          wrapper.appendChild(input);
          wrapper.appendChild(hint);
        } else {
          wrapper.appendChild(input);
          if (field.type === "file") {
            const hint = document.createElement("span");
            hint.className = "field-hint";
            hint.textContent = "JPEG, PNG, GIF, or WebP; up to 5 MB. Uploads are saved in uploads/.";
            wrapper.appendChild(hint);
          }
        }
        holder.appendChild(wrapper);
      }
      byId("modal").hidden = false;
      holder.querySelector("input, select, textarea")?.focus();
    }

    function closeEditor() {
      byId("modal").hidden = true;
      byId("editorForm").reset();
    }
    byId("closeModalBtn").addEventListener("click", closeEditor);
    byId("cancelModalBtn").addEventListener("click", closeEditor);
    byId("modal").addEventListener("click", event => {
      if (event.target === byId("modal")) closeEditor();
    });

    function openQrModal(tableNumber) {
      const menuUrl = new URL("index.html", window.location.href);
      menuUrl.searchParams.set("table", tableNumber);
      const qrUrl = qrEndpoint(tableNumber);

      byId("qrModalTitle").textContent = `Table ${tableNumber} QR code`;
      byId("qrLabel").textContent = `TABLE ${tableNumber}`;
      byId("qrMenuUrl").textContent = menuUrl.toString();
      byId("qrError").hidden = true;
      byId("qrImage").hidden = false;
      byId("qrImage").src = qrUrl;
      byId("downloadQr").href = qrUrl;
      byId("downloadQr").download = `${tableNumber}-menu-qr.svg`;
      byId("qrModal").hidden = false;
      document.body.style.overflow = "hidden";
      byId("closeQrModal").focus();
    }

    function closeQrModal() {
      byId("qrModal").hidden = true;
      document.body.style.overflow = "";
    }

    byId("qrImage").addEventListener("error", () => {
      byId("qrImage").hidden = true;
      byId("qrError").hidden = false;
    });
    byId("closeQrModal").addEventListener("click", closeQrModal);
    byId("qrModal").addEventListener("click", event => {
      if (event.target === byId("qrModal")) closeQrModal();
    });
    byId("printQr").addEventListener("click", () => window.print());
    document.addEventListener("keydown", event => {
      if (event.key === "Escape" && !byId("qrModal").hidden) closeQrModal();
    });

    byId("editorForm").addEventListener("submit", async event => {
      event.preventDefault();
      const payload = {};
      let imageUpload = null;
      for (const field of editorFields[editResource]) {
        const input = event.currentTarget.elements[field.key];
        if (field.type === "file") {
          imageUpload = input.files[0] || null;
        } else if (field.type === "checkbox") {
          payload[field.key] = input.checked;
        } else if (field.key === "category_id") {
          payload[field.key] = input.value ? Number(input.value) : null;
        } else if (field.key === "price") {
          payload[field.key] = Number(input.value);
        } else if (field.key === "password" && !input.value && editId) {
          continue;
        } else if (field.key === "password" && !input.value) {
          payload[field.key] = "";
        } else {
          payload[field.key] = input.value;
        }
      }
      try {
        if (imageUpload) {
          const form = new FormData();
          form.append("image", imageUpload);
          const uploadedImage = await api("menu_image", "POST", form);
          payload.image_path = uploadedImage.image_path;
        }
        await api(editResource, editId ? "PUT" : "POST", payload, editId);
        closeEditor();
        notify(editId ? "Changes saved." : "Added successfully.");
        await showView(currentView);
      } catch (error) {
        notify(error.message, true);
      }
    });

    function bindResourceActions() {
      document.querySelectorAll("[data-view-qr-table]").forEach(button => {
        button.addEventListener("click", () => openQrModal(button.dataset.viewQrTable));
      });
      document.querySelectorAll("[data-copy-menu-link]").forEach(button => {
        button.addEventListener("click", async () => {
          try {
            await navigator.clipboard.writeText(button.dataset.copyMenuLink);
            notify("Table-specific menu link copied. Use it when creating the table's QR code.");
          } catch {
            notify("Copy is unavailable here. Select and copy the menu link shown in the table.", true);
          }
        });
      });
      document.querySelectorAll("[data-edit-resource]").forEach(button => {
        button.addEventListener("click", async () => {
          const resource = button.dataset.editResource;
          const id = button.dataset.editId;
          try {
            const record = await api(resource, "GET", null, id);
            await openEditor(resource, record);
          } catch (error) {
            notify(error.message, true);
          }
        });
      });
      document.querySelectorAll("[data-delete-resource]").forEach(button => {
        button.addEventListener("click", async () => {
          if (!confirm("Delete this record? This cannot be undone.")) return;
          try {
            await api(button.dataset.deleteResource, "DELETE", {}, button.dataset.deleteId);
            notify("Deleted successfully.");
            await showView(currentView);
          } catch (error) {
            notify(error.message, true);
          }
        });
      });
    }

    checkSession();
  </script>
</body>
</html>
