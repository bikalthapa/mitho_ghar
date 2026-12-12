const BOT_ID = "waiterbot-01";

const ALLOWED_ORIGINS = [
  "https://mithoghar.free.je",
  "http://mithoghar.free.je",
  "http://localhost:8080",
  "http://127.0.0.1:5500",
];

function corsHeaders(request) {
  const origin = request.headers.get("Origin") || "";
  const allowOrigin = ALLOWED_ORIGINS.includes(origin) ? origin : ALLOWED_ORIGINS[0];

  return {
    "Access-Control-Allow-Origin": allowOrigin,
    "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
    "Access-Control-Allow-Headers": "Content-Type, Authorization, X-Bridge-Secret, Accept",
    "Access-Control-Max-Age": "86400",
    "Vary": "Origin",
  };
}

function json(data, status = 200, request = null) {
  const headers = {
    "Cache-Control": "no-store",
    ...(request ? corsHeaders(request) : {}),
  };

  return Response.json(data, {
    status,
    headers,
  });
}

function checkSecret(received, expected) {
  if (!received || !expected || received.length !== expected.length) {
    return false;
  }

  let result = 0;
  for (let i = 0; i < received.length; i++) {
    result |= received.charCodeAt(i) ^ expected.charCodeAt(i);
  }

  return result === 0;
}

function authorized(request, env, type) {
  if (type === "php") {
    return checkSecret(
      request.headers.get("X-Bridge-Secret"),
      env.BRIDGE_SECRET
    );
  }

  return checkSecret(
    request.headers.get("Authorization"),
    env.BOT_TOKEN ? "Bearer " + env.BOT_TOKEN : ""
  );
}

async function parseJsonBody(request) {
  try {
    return { ok: true, data: await request.json() };
  } catch {
    return { ok: false, error: "Invalid JSON body" };
  }
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    const path = url.pathname;
    const method = request.method;

    // Handle browser CORS preflight requests
    if (method === "OPTIONS") {
      return new Response(null, {
        status: 204,
        headers: corsHeaders(request),
      });
    }

    try {
      // HEALTH CHECK
      if (path === "/health" && method === "GET") {
        const result = await env.DB.prepare(
          "SELECT COUNT(*) AS total FROM missions"
        ).first();

        return json({
          ok: true,
          service: "waiterbot-bridge",
          database: "connected",
          missions: result.total,
        }, 200, request);
      }

      // PHP: SEND READY ORDER
      if (path === "/internal/enqueue" && method === "POST") {
        if (!authorized(request, env, "php")) {
          return json({ error: "Unauthorized" }, 401, request);
        }

        const parsed = await parseJsonBody(request);
        if (!parsed.ok) {
          return json({ error: parsed.error }, 400, request);
        }
        const body = parsed.data;

        const tableNum = Number(body.table_number);
        if (
          !body.order_id ||
          !Number.isInteger(tableNum) ||
          tableNum < 1
        ) {
          return json({ error: "Invalid order data" }, 400, request);
        }

        const orderId = String(body.order_id);
        if (orderId.length > 64) {
          return json({ error: "Invalid order ID" }, 400, request);
        }

        await env.DB.prepare(`
          INSERT OR IGNORE INTO missions (
            id, order_id, order_number, table_number,
            status, created_at
          )
          VALUES (?, ?, ?, ?, 'pending', ?)
        `).bind(
          crypto.randomUUID(),
          orderId,
          String(body.order_number || ""),
          tableNum,
          Math.floor(Date.now() / 1000)
        ).run();

        const mission = await env.DB.prepare(`
          SELECT id, order_id, order_number,
                 table_number, status
          FROM missions
          WHERE order_id = ?
        `).bind(orderId).first();

        return json({ ok: true, mission }, 200, request);
      }

      // ESP32: GET NEXT MISSION
      if (path === "/v1/robot/tasks" && method === "GET") {
        if (!authorized(request, env, "bot")) {
          return json({ error: "Unauthorized" }, 401, request);
        }

        // Resume an existing mission after reconnection.
        let task = await env.DB.prepare(`
          SELECT id, order_id, order_number, table_number
          FROM missions
          WHERE status = 'claimed' AND bot_id = ?
          ORDER BY claimed_at ASC
          LIMIT 1
        `).bind(BOT_ID).first();

        // Claim a new mission if none is active.
        if (!task) {
          task = await env.DB.prepare(`
            UPDATE missions
            SET status = 'claimed',
                bot_id = ?,
                claimed_at = ?
            WHERE id = (
              SELECT id FROM missions
              WHERE status = 'pending'
              ORDER BY created_at ASC, id ASC
              LIMIT 1
            )
            AND status = 'pending'
            RETURNING id, order_id, order_number, table_number
          `).bind(
            BOT_ID,
            Math.floor(Date.now() / 1000)
          ).first();
        }

        return json({
          ok: true,
          task: task || null,
        }, 200, request);
      }

      // ESP32: REPORT DELIVERY
      if (path === "/v1/robot/complete" && method === "POST") {
        if (!authorized(request, env, "bot")) {
          return json({ error: "Unauthorized" }, 401, request);
        }

        const parsed = await parseJsonBody(request);
        if (!parsed.ok) {
          return json({ error: parsed.error }, 400, request);
        }
        const body = parsed.data;

        if (
          typeof body.task_id !== "string" ||
          !["served", "failed"].includes(body.result)
        ) {
          return json({ error: "Invalid completion data" }, 400, request);
        }

        const result = await env.DB.prepare(`
          UPDATE missions
          SET status = ?, completed_at = ?
          WHERE id = ?
            AND bot_id = ?
            AND status = 'claimed'
        `).bind(
          body.result,
          Math.floor(Date.now() / 1000),
          body.task_id,
          BOT_ID
        ).run();

        if (result.meta.changes === 0) {
          const existing = await env.DB.prepare(`
            SELECT status FROM missions
            WHERE id = ? AND bot_id = ?
          `).bind(body.task_id, BOT_ID).first();

          if (existing && existing.status === body.result) {
            return json({ ok: true, duplicate: true }, 200, request);
          }

          return json({ error: "Mission not found" }, 409, request);
        }

        return json({ ok: true }, 200, request);
      }

      // PHP: GET COMPLETED MISSIONS
      if (path === "/internal/completed" && method === "GET") {
        if (!authorized(request, env, "php")) {
          return json({ error: "Unauthorized" }, 401, request);
        }

        const limit = Math.min(
          50,
          Math.max(1, Number(url.searchParams.get("limit")) || 50)
        );

        const result = await env.DB.prepare(`
          SELECT id, order_id, status
          FROM missions
          WHERE status = 'served'
            AND synced_at IS NULL
          ORDER BY completed_at ASC
          LIMIT ?
        `).bind(limit).all();

        return json({
          ok: true,
          missions: result.results,
        }, 200, request);
      }

      // PHP: ACKNOWLEDGE MYSQL SYNC
      if (path === "/internal/ack" && method === "POST") {
        if (!authorized(request, env, "php")) {
          return json({ error: "Unauthorized" }, 401, request);
        }

        const parsed = await parseJsonBody(request);
        if (!parsed.ok) {
          return json({ error: parsed.error }, 400, request);
        }
        const body = parsed.data;

        if (
          !Array.isArray(body.ids) ||
          body.ids.length > 50 ||
          !body.ids.every(id => typeof id === "string")
        ) {
          return json({ error: "Invalid IDs" }, 400, request);
        }

        const now = Math.floor(Date.now() / 1000);

        if (body.ids.length > 0) {
          await env.DB.batch(
            body.ids.map(id =>
              env.DB.prepare(`
                UPDATE missions
                SET synced_at = ?
                WHERE id = ?
                  AND status = 'served'
                  AND synced_at IS NULL
              `).bind(now, id)
            )
          );
        }

        return json({ ok: true }, 200, request);
      }

      return json({ error: "Endpoint not found" }, 404, request);
    } catch (error) {
      console.error("Worker error:", error);

      return json({
        ok: false,
        error: "Internal server error",
      }, 500, request);
    }
  },
};