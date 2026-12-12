const BOT_ID = "waiterbot-01";
const PHP_ORDER_CALLBACK_URL =
  "https://mithoghar.free.je/api/index.php?resource=worker_callback";

const CORS_HEADERS = {
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
  "Access-Control-Allow-Headers": "Content-Type, Authorization, X-Bridge-Secret, Accept",
  "Access-Control-Max-Age": "86400",
};

function json(data, status = 200) {
  return Response.json(data, {
    status,
    headers: {
      "Cache-Control": "no-store",
      ...CORS_HEADERS,
    },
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

async function syncServedMissionToPhp(env, missionId) {
  const mission = await env.DB.prepare(`
    SELECT order_id, status, synced_at
    FROM missions
    WHERE id = ? AND bot_id = ?
  `).bind(missionId, BOT_ID).first();

  if (!mission || mission.status !== "served") {
    throw new Error("Served mission could not be loaded for PHP synchronization.");
  }
  if (mission.synced_at !== null) {
    return;
  }
  if (!env.BRIDGE_SECRET) {
    throw new Error("Worker bridge secret is not configured.");
  }

  const response = await fetch(PHP_ORDER_CALLBACK_URL, {
    method: "POST",
    headers: {
      "Accept": "application/json",
      "Content-Type": "application/json",
      "X-Bridge-Secret": env.BRIDGE_SECRET,
    },
    body: JSON.stringify({ order_id: String(mission.order_id) }),
  });
  let payload;
  try {
    payload = await response.json();
  } catch {
    throw new Error(`PHP callback returned non-JSON (HTTP ${response.status}).`);
  }

  if (!response.ok) {
    const phpError = typeof payload?.error === "string"
      ? payload.error
      : payload?.error?.message;
    const detail = typeof phpError === "string"
      ? phpError.replace(/[\r\n]/g, " ").slice(0, 180)
      : "PHP rejected the callback.";
    throw new Error(`PHP returned HTTP ${response.status}: ${detail}`);
  }
  if (payload?.data?.status !== "served" ||
      String(payload.data.order_id) !== String(mission.order_id)) {
    throw new Error(
      `PHP did not confirm this order as served (HTTP ${response.status}).`
    );
  }

  await env.DB.prepare(`
    UPDATE missions
    SET synced_at = ?
    WHERE id = ? AND status = 'served' AND synced_at IS NULL
  `).bind(Math.floor(Date.now() / 1000), missionId).run();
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
        headers: CORS_HEADERS,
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
        });
      }

      // PHP: SEND READY ORDER
      if (path === "/internal/enqueue" && method === "POST") {
        if (!authorized(request, env, "php")) {
          return json({ error: "Unauthorized" }, 401);
        }

        const parsed = await parseJsonBody(request);
        if (!parsed.ok) {
          return json({ error: parsed.error }, 400);
        }
        const body = parsed.data;

        const tableNum = Number(body.table_number);
        if (
          !body.order_id ||
          !Number.isInteger(tableNum) ||
          tableNum < 1
        ) {
          return json({ error: "Invalid order data" }, 400);
        }

        const orderId = String(body.order_id);
        if (orderId.length > 64) {
          return json({ error: "Invalid order ID" }, 400);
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

        return json({ ok: true, mission });
      }

      // ESP32: GET NEXT MISSION
      if (path === "/v1/robot/tasks" && method === "GET") {
        if (!authorized(request, env, "bot")) {
          return json({ error: "Unauthorized" }, 401);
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
        });
      }

      // ESP32: REPORT DELIVERY
      if (path === "/v1/robot/complete" && method === "POST") {
        if (!authorized(request, env, "bot")) {
          return json({ error: "Unauthorized" }, 401);
        }

        const parsed = await parseJsonBody(request);
        if (!parsed.ok) {
          return json({ error: parsed.error }, 400);
        }
        const body = parsed.data;

        if (
          typeof body.task_id !== "string" ||
          !["served", "failed"].includes(body.result)
        ) {
          return json({ error: "Invalid completion data" }, 400);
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
            if (body.result === "served") {
              try {
                await syncServedMissionToPhp(env, body.task_id);
              } catch (error) {
                const detail = error instanceof Error ? error.message : String(error);
                console.error(`PHP order callback failed: ${detail}`);
                return json({
                  error: `Delivery is saved in the Worker, but the restaurant order update failed; retrying. ${detail}`,
                }, 502);
              }
            }
            return json({ ok: true, duplicate: true });
          }

          return json({ error: "Mission not found" }, 409);
        }

        if (body.result === "served") {
          try {
            await syncServedMissionToPhp(env, body.task_id);
          } catch (error) {
            const detail = error instanceof Error ? error.message : String(error);
            console.error(`PHP order callback failed: ${detail}`);
            return json({
              error: `Delivery is saved in the Worker, but the restaurant order update failed; retrying. ${detail}`,
            }, 502);
          }
        }

        return json({ ok: true });
      }

      // PHP: GET COMPLETED MISSIONS
      if (path === "/internal/completed" && method === "GET") {
        if (!authorized(request, env, "php")) {
          return json({ error: "Unauthorized" }, 401);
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
        });
      }

      // PHP: ACKNOWLEDGE MYSQL SYNC
      if (path === "/internal/ack" && method === "POST") {
        if (!authorized(request, env, "php")) {
          return json({ error: "Unauthorized" }, 401);
        }

        const parsed = await parseJsonBody(request);
        if (!parsed.ok) {
          return json({ error: parsed.error }, 400);
        }
        const body = parsed.data;

        if (
          !Array.isArray(body.ids) ||
          body.ids.length > 50 ||
          !body.ids.every(id => typeof id === "string")
        ) {
          return json({ error: "Invalid IDs" }, 400);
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

        return json({ ok: true });
      }

      return json({ error: "Endpoint not found" }, 404);
    } catch (error) {
      console.error("Worker error:", error);

      return json({
        ok: false,
        error: "Internal server error",
      }, 500);
    }
  },
};