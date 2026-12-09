<?php
declare(strict_types=1);

/**
 * Mitho Ghar - WebSocket server for the ESP32-S3 serving bot.
 *
 * Run from the command line:   BOT_TOKEN=your-long-secret php server.php
 * Optional env vars:           BOT_WS_HOST (default 0.0.0.0), BOT_WS_PORT (default 8080)
 *
 * Connect from the ESP32:      ws://<server-ip>:8080/?token=your-long-secret
 *
 * SERVER -> BOT
 *   {"event":"order_ready","order_id":12,"order_number":"MG-...","table_number":"T05"}
 *   {"event":"ready_orders","orders":[...]}            (reply to get_ready)
 *   {"event":"served","ok":true,"order_id":12,"table_number":"T05"}
 *   {"event":"error","message":"..."}
 *
 * BOT -> SERVER
 *   {"action":"get_ready"}                              list all orders currently 'ready'
 *   {"action":"mark_served","order_id":12}              mark served (or use "order_number")
 *   {"action":"ping"}                                   -> {"event":"pong"}
 *
 * Any message may carry "request_id"; it is echoed back in the reply.
 */

if (PHP_SAPI !== 'cli') {
    http_response_code(403);
    exit("This script must be run from the command line.\n");
}

mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);
require_once __DIR__ . '/../config/database.php';

const POLL_INTERVAL = 1.0;   // seconds between DB checks
const PING_INTERVAL = 20;    // seconds between server pings
const IDLE_TIMEOUT  = 60;    // drop clients silent for this long
const MAX_FRAME     = 65536; // max incoming payload (bytes)
const MAX_HEADERS   = 8192;

final class BotServer
{
    private $server;
    /** @var array<int, array> */
    private array $clients = [];
    private ?mysqli $db = null;
    private string $token;
    private float $lastPoll = 0.0;
    private int $lastPing = 0;

    public function __construct(string $host, int $port, string $token)
    {
        $this->token = $token;
        $this->server = stream_socket_server("tcp://$host:$port", $errno, $errstr);
        if (!$this->server) {
            fwrite(STDERR, "Cannot listen on $host:$port - $errstr ($errno)\n");
            exit(1);
        }
        stream_set_blocking($this->server, false);
        $this->log("Listening on $host:$port");
    }

    public function run(): void
    {
        while (true) {
            $read = [$this->server];
            foreach ($this->clients as $c) {
                $read[] = $c['sock'];
            }
            $write = $except = null;
            if (@stream_select($read, $write, $except, 0, 250000) === false) {
                continue;
            }

            foreach ($read as $sock) {
                if ($sock === $this->server) {
                    $conn = @stream_socket_accept($this->server, 0);
                    if ($conn) {
                        stream_set_blocking($conn, false);
                        $this->clients[(int)$conn] = [
                            'sock' => $conn, 'buf' => '', 'frag' => '', 'fragOp' => 0,
                            'shaken' => false, 'announced' => [],
                            'seen' => time(),
                        ];
                    }
                    continue;
                }
                $id = (int)$sock;
                $data = @fread($sock, 8192);
                if ($data === false || ($data === '' && feof($sock))) {
                    $this->drop($id);
                    continue;
                }
                if ($data === '') {
                    continue;
                }
                $this->clients[$id]['seen'] = time();
                $this->clients[$id]['buf'] .= $data;
                $this->process($id);
            }

            $now = microtime(true);
            if ($now - $this->lastPoll >= POLL_INTERVAL) {
                $this->lastPoll = $now;
                $this->pollReadyOrders();
            }
            $this->housekeeping();
        }
    }

    /* ---------------- connection handling ---------------- */

    private function process(int $id): void
    {
        if (!isset($this->clients[$id])) {
            return;
        }
        if (!$this->clients[$id]['shaken']) {
            $this->handshake($id);
            return;
        }
        $this->readFrames($id);
    }

    private function handshake(int $id): void
    {
        $buf = $this->clients[$id]['buf'];
        $end = strpos($buf, "\r\n\r\n");
        if ($end === false) {
            if (strlen($buf) > MAX_HEADERS) {
                $this->drop($id);
            }
            return;
        }

        $lines = explode("\r\n", substr($buf, 0, $end));
        $requestLine = array_shift($lines);
        $headers = [];
        foreach ($lines as $line) {
            if (strpos($line, ':') !== false) {
                [$k, $v] = explode(':', $line, 2);
                $headers[strtolower(trim($k))] = trim($v);
            }
        }

        if (!preg_match('#^GET (\S+) HTTP/1\.1$#', $requestLine, $m)
            || strtolower($headers['upgrade'] ?? '') !== 'websocket'
            || empty($headers['sec-websocket-key'])) {
            $this->httpReject($id, '400 Bad Request');
            return;
        }

        parse_str((string)parse_url($m[1], PHP_URL_QUERY), $query);
        $given = $headers['x-bot-token'] ?? ($query['token'] ?? '');
        if (!is_string($given) || !hash_equals($this->token, $given)) {
            $this->log("Rejected connection (bad token) from " . $this->peer($id));
            $this->httpReject($id, '401 Unauthorized');
            return;
        }

        $accept = base64_encode(sha1($headers['sec-websocket-key'] . '258EAFA5-E914-47DA-95CA-C5AB0DC85B11', true));
        $this->rawWrite($id, "HTTP/1.1 101 Switching Protocols\r\n"
            . "Upgrade: websocket\r\nConnection: Upgrade\r\n"
            . "Sec-WebSocket-Accept: $accept\r\n\r\n");

        $this->clients[$id]['shaken'] = true;
        $this->clients[$id]['buf'] = (string)substr($buf, $end + 4);
        $this->log("Bot connected: " . $this->peer($id));

        // Send everything that is already ready so a reconnecting bot does not miss orders.
        $this->pollReadyOrders($id);
        $this->readFrames($id);
    }

    private function readFrames(int $id): void
    {
        while (isset($this->clients[$id])) {
            $buf = &$this->clients[$id]['buf'];
            if (strlen($buf) < 2) {
                return;
            }
            $b1 = ord($buf[0]);
            $b2 = ord($buf[1]);
            $fin = ($b1 & 0x80) !== 0;
            $opcode = $b1 & 0x0F;
            $masked = ($b2 & 0x80) !== 0;
            $len = $b2 & 0x7F;
            $offset = 2;

            if ($len === 126) {
                if (strlen($buf) < 4) return;
                $len = unpack('n', substr($buf, 2, 2))[1];
                $offset = 4;
            } elseif ($len === 127) {
                if (strlen($buf) < 10) return;
                $len = unpack('J', substr($buf, 2, 8))[1];
                $offset = 10;
            }

            if (!$masked) {
                $this->closeClient($id, 1002);
                return;
            }
            if ($len > MAX_FRAME) {
                $this->closeClient($id, 1009);
                return;
            }
            if (strlen($buf) < $offset + 4 + $len) {
                return;
            }

            $mask = substr($buf, $offset, 4);
            $payload = substr($buf, $offset + 4, $len);
            $buf = (string)substr($buf, $offset + 4 + $len);
            unset($buf);

            for ($i = 0; $i < $len; $i++) {
                $payload[$i] = $payload[$i] ^ $mask[$i & 3];
            }

            switch ($opcode) {
                case 0x8: // close
                    $this->closeClient($id, 1000);
                    return;
                case 0x9: // ping
                    $this->rawWrite($id, $this->frame($payload, 0xA));
                    break;
                case 0xA: // pong
                    break;
                case 0x1:
                case 0x2:
                case 0x0:
                    if ($opcode !== 0x0) {
                        $this->clients[$id]['fragOp'] = $opcode;
                        $this->clients[$id]['frag'] = '';
                    }
                    $this->clients[$id]['frag'] .= $payload;
                    if (strlen($this->clients[$id]['frag']) > MAX_FRAME) {
                        $this->closeClient($id, 1009);
                        return;
                    }
                    if ($fin) {
                        $msg = $this->clients[$id]['frag'];
                        $this->clients[$id]['frag'] = '';
                        $this->handleMessage($id, $msg);
                    }
                    break;
                default:
                    $this->closeClient($id, 1002);
                    return;
            }
        }
    }

    /* ---------------- commands from the bot ---------------- */

    private function handleMessage(int $id, string $raw): void
    {
        $msg = json_decode($raw, true);
        if (!is_array($msg) || !isset($msg['action']) || !is_string($msg['action'])) {
            $this->sendJson($id, ['event' => 'error', 'message' => 'Message must be JSON with an "action" field.']);
            return;
        }
        $reqId = $msg['request_id'] ?? null;
        $extra = $reqId !== null ? ['request_id' => $reqId] : [];

        try {
            switch ($msg['action']) {
                case 'ping':
                    $this->sendJson($id, ['event' => 'pong'] + $extra);
                    break;

                case 'get_ready':
                    $this->sendJson($id, ['event' => 'ready_orders', 'orders' => $this->fetchReadyOrders()] + $extra);
                    break;

                case 'mark_served':
                    $this->sendJson($id, $this->markServed($msg) + $extra);
                    break;

                default:
                    $this->sendJson($id, ['event' => 'error', 'message' => 'Unknown action.'] + $extra);
            }
        } catch (Throwable $e) {
            $this->log('Error handling message: ' . $e->getMessage());
            $this->sendJson($id, ['event' => 'error', 'message' => 'Server error.'] + $extra);
        }
    }

    private function markServed(array $msg): array
    {
        $db = $this->db();

        if (isset($msg['order_id'])) {
            $orderId = filter_var($msg['order_id'], FILTER_VALIDATE_INT);
            if ($orderId === false || $orderId < 1) {
                return ['event' => 'error', 'message' => 'order_id must be a positive integer.'];
            }
            $stmt = $db->prepare("SELECT o.id, o.status, dt.table_number FROM orders o
                                  LEFT JOIN dining_tables dt ON dt.id = o.table_id WHERE o.id = ?");
            $stmt->bind_param('i', $orderId);
        } elseif (isset($msg['order_number']) && is_string($msg['order_number'])
                  && preg_match('/^MG-[A-F0-9]{16}$/', $msg['order_number'])) {
            $stmt = $db->prepare("SELECT o.id, o.status, dt.table_number FROM orders o
                                  LEFT JOIN dining_tables dt ON dt.id = o.table_id WHERE o.order_number = ?");
            $stmt->bind_param('s', $msg['order_number']);
        } else {
            return ['event' => 'error', 'message' => 'Provide a valid order_id or order_number.'];
        }

        $stmt->execute();
        $order = $stmt->get_result()->fetch_assoc();
        $stmt->close();
        if (!$order) {
            return ['event' => 'served', 'ok' => false, 'message' => 'Order not found.'];
        }

        $id = (int)$order['id'];
        // Only a 'ready' order can become 'served' (atomic, race-safe).
        $upd = $db->prepare("UPDATE orders SET status = 'served' WHERE id = ? AND status = 'ready'");
        $upd->bind_param('i', $id);
        $upd->execute();
        $changed = $upd->affected_rows === 1;
        $upd->close();

        if (!$changed) {
            return [
                'event' => 'served', 'ok' => false, 'order_id' => $id,
                'message' => "Order is '{$order['status']}', only 'ready' orders can be marked served.",
            ];
        }

        $this->log("Order #$id served (table {$order['table_number']})");
        return ['event' => 'served', 'ok' => true, 'order_id' => $id, 'table_number' => $order['table_number']];
    }

    /* ---------------- database polling ---------------- */

    private function db(): mysqli
    {
        if ($this->db === null) {
            $this->db = db();
        }
        return $this->db;
    }

    private function fetchReadyOrders(): array
    {
        try {
            $rows = $this->db()->query("
                SELECT o.id AS order_id, o.order_number, dt.table_number
                FROM orders o
                LEFT JOIN dining_tables dt ON dt.id = o.table_id
                WHERE o.status = 'ready'
                ORDER BY o.created_at, o.id
                LIMIT 50
            ")->fetch_all(MYSQLI_ASSOC);
        } catch (Throwable $e) {
            // Connection may have gone away: drop it and reconnect on next call.
            $this->db = null;
            throw $e;
        }
        foreach ($rows as &$r) {
            $r['order_id'] = (int)$r['order_id'];
        }
        return $rows;
    }

    /** Push newly 'ready' orders to authenticated bots (all, or just $only). */
    private function pollReadyOrders(?int $only = null): void
    {
        try {
            $ready = $this->fetchReadyOrders();
        } catch (Throwable $e) {
            $this->log('DB poll failed: ' . $e->getMessage());
            return;
        }
        $readyIds = array_column($ready, 'order_id');

        foreach ($this->clients as $id => &$c) {
            if (!$c['shaken'] || ($only !== null && $id !== $only)) {
                continue;
            }
            // Forget orders that are no longer ready so they can be re-announced if needed.
            $c['announced'] = array_values(array_intersect($c['announced'], $readyIds));
            foreach ($ready as $order) {
                if (!in_array($order['order_id'], $c['announced'], true)) {
                    $c['announced'][] = $order['order_id'];
                    $this->sendJson($id, ['event' => 'order_ready'] + $order);
                }
            }
        }
        unset($c);
    }

    /* ---------------- low-level helpers ---------------- */

    private function housekeeping(): void
    {
        $now = time();
        foreach ($this->clients as $id => $c) {
            if ($now - $c['seen'] > IDLE_TIMEOUT) {
                $this->log("Dropping idle client " . $this->peer($id));
                $this->drop($id);
            }
        }
        if ($now - $this->lastPing >= PING_INTERVAL) {
            $this->lastPing = $now;
            foreach ($this->clients as $id => $c) {
                if ($c['shaken']) {
                    $this->rawWrite($id, $this->frame('', 0x9));
                }
            }
        }
    }

    private function sendJson(int $id, array $data): void
    {
        $this->rawWrite($id, $this->frame(json_encode($data, JSON_UNESCAPED_SLASHES | JSON_UNESCAPED_UNICODE), 0x1));
    }

    private function frame(string $payload, int $opcode): string
    {
        $len = strlen($payload);
        $head = chr(0x80 | $opcode);
        if ($len < 126) {
            $head .= chr($len);
        } elseif ($len < 65536) {
            $head .= chr(126) . pack('n', $len);
        } else {
            $head .= chr(127) . pack('J', $len);
        }
        return $head . $payload;
    }

    private function rawWrite(int $id, string $data): void
    {
        if (!isset($this->clients[$id])) {
            return;
        }
        $sock = $this->clients[$id]['sock'];
        $total = strlen($data);
        $sent = 0;
        $tries = 0;
        while ($sent < $total) {
            $n = @fwrite($sock, substr($data, $sent));
            if ($n === false) {
                $this->drop($id);
                return;
            }
            if ($n === 0) {
                if (++$tries > 50) { // ~0.5s of a stuck socket
                    $this->drop($id);
                    return;
                }
                usleep(10000);
                continue;
            }
            $sent += $n;
        }
    }

    private function httpReject(int $id, string $status): void
    {
        $this->rawWrite($id, "HTTP/1.1 $status\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
        $this->drop($id);
    }

    private function closeClient(int $id, int $code): void
    {
        $this->rawWrite($id, $this->frame(pack('n', $code), 0x8));
        $this->drop($id);
    }

    private function drop(int $id): void
    {
        if (isset($this->clients[$id])) {
            @fclose($this->clients[$id]['sock']);
            unset($this->clients[$id]);
        }
    }

    private function peer(int $id): string
    {
        return isset($this->clients[$id]) ? (string)@stream_socket_get_name($this->clients[$id]['sock'], true) : 'unknown';
    }

    private function log(string $msg): void
    {
        echo '[' . date('Y-m-d H:i:s') . "] $msg\n";
    }
}

$token = getenv('BOT_TOKEN') ?: '';
if (strlen($token) < 16) {
    fwrite(STDERR, "Set a BOT_TOKEN environment variable of at least 16 characters.\n");
    exit(1);
}

(new BotServer(
    getenv('BOT_WS_HOST') ?: '0.0.0.0',
    (int)(getenv('BOT_WS_PORT') ?: 8080),
    $token
))->run();