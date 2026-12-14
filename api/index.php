<?php

declare(strict_types=1);

session_set_cookie_params([
    'httponly' => true,
    'secure' => !empty($_SERVER['HTTPS']) && $_SERVER['HTTPS'] !== 'off',
    'samesite' => 'Lax',
]);
session_start();

header('Content-Type: application/json; charset=utf-8');
header('Cache-Control: no-store');
header('X-Content-Type-Options: nosniff');

require_once __DIR__ . '/../config/database.php';
mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);

class ApiException extends RuntimeException
{
    public int $status;

    public function __construct(int $status, string $message)
    {
        parent::__construct($message);
        $this->status = $status;
    }
}

require_once __DIR__ . '/../includes/worker_bridge.php';

function respond(int $status, array $payload): void
{
    $responseBody = json_encode(
        $payload,
        JSON_UNESCAPED_SLASHES | JSON_UNESCAPED_UNICODE
    );
    if ($responseBody === false) {
        error_log('Could not encode the API response.');
        $responseBody = '';
    }
    logBotApiExchange($status, $responseBody);
    http_response_code($status);
    echo $responseBody;
    exit;
}

function logBotApiExchange(int $status, string $responseBody): void
{
    if (($_GET['resource'] ?? '') !== 'bot') {
        return;
    }

    $rawRequestBody = file_get_contents('php://input');
    $requestBody = [];
    if (is_string($rawRequestBody) && trim($rawRequestBody) !== '') {
        $decodedRequestBody = json_decode($rawRequestBody, true);
        $requestBody = json_last_error() === JSON_ERROR_NONE
            ? $decodedRequestBody
            : '[invalid JSON]';
    }

    $decodedResponseBody = json_decode($responseBody, true);
    $action = is_string($_GET['action'] ?? null) ? $_GET['action'] : '';
    $record = [
        'timestamp' => date(DATE_ATOM),
        'request' => [
            'method' => $_SERVER['REQUEST_METHOD'] ?? 'UNKNOWN',
            'path' => '/api/index.php?resource=bot&action=' . rawurlencode($action),
            'action' => $action,
            'body' => $requestBody,
        ],
        'response' => [
            'http_status' => $status,
            'body' => json_last_error() === JSON_ERROR_NONE
                ? $decodedResponseBody
                : $responseBody,
        ],
    ];
    $line = json_encode(
        $record,
        JSON_UNESCAPED_SLASHES | JSON_UNESCAPED_UNICODE
    );
    if ($line === false) {
        error_log('Could not encode the bot API exchange log entry.');
        return;
    }

    $logDirectory = __DIR__ . '/../logs';
    if (!is_dir($logDirectory) &&
        !mkdir($logDirectory, 0750, true) &&
        !is_dir($logDirectory)) {
        error_log('Could not create the bot API log directory.');
        return;
    }

    $logFile = $logDirectory . '/bot_api.log';
    if (file_put_contents($logFile, $line . PHP_EOL, FILE_APPEND | LOCK_EX) === false) {
        error_log('Could not write the bot API exchange log.');
    }
}

function success($data, int $status = 200): void
{
    respond($status, ['data' => $data]);
}

function apiError(int $status, string $message): void
{
    throw new ApiException($status, $message);
}

function requestBody(): array
{
    $raw = file_get_contents('php://input');
    if ($raw === false || trim($raw) === '') {
        return [];
    }

    $body = json_decode($raw, true);
    if (!is_array($body) || json_last_error() !== JSON_ERROR_NONE) {
        apiError(400, 'Request body must be valid JSON.');
    }

    return $body;
}

function requireUser(array $roles = []): array
{
    $user = $_SESSION['user'] ?? null;
    if (!is_array($user)) {
        apiError(401, 'Authentication is required.');
    }
    if ($roles && !in_array($user['role'] ?? '', $roles, true)) {
        apiError(403, 'You do not have permission to perform this operation.');
    }

    return $user;
}

function requireCsrf(): void
{
    $token = $_SERVER['HTTP_X_CSRF_TOKEN'] ?? '';
    $expected = $_SESSION['csrf_token'] ?? '';
    if (!is_string($token) || !is_string($expected) || $expected === '' || !hash_equals($expected, $token)) {
        apiError(403, 'Invalid or missing CSRF token.');
    }
}

function requireBotKey(): void
{
    $given = $_SERVER['HTTP_X_BOT_KEY'] ?? '';
    if (strlen(BOT_KEY) < 16) {
        apiError(503, 'Set a BOT_KEY of at least 16 characters in config/database.php.');
    }
    if (!is_string($given) || !hash_equals(BOT_KEY, $given)) {
        apiError(401, 'Invalid or missing bot key.');
    }
}

function requireId(): int
{
    $id = filter_var($_GET['id'] ?? null, FILTER_VALIDATE_INT);
    if ($id === false || $id < 1) {
        apiError(400, 'A valid positive id is required.');
    }

    return $id;
}

function textLength(string $value): int
{
    return function_exists('mb_strlen') ? mb_strlen($value, 'UTF-8') : strlen($value);
}

function requiredString(array $body, string $key, int $maxLength): string
{
    $value = $body[$key] ?? null;
    if (!is_string($value)) {
        apiError(422, "$key must be a string.");
    }

    $value = trim($value);
    if ($value === '' || textLength($value) > $maxLength) {
        apiError(422, "$key is required and must be no longer than $maxLength characters.");
    }

    return $value;
}

function optionalString(array $body, string $key, int $maxLength): ?string
{
    $value = $body[$key] ?? null;
    if ($value === null || $value === '') {
        return null;
    }
    if (!is_string($value) || textLength($value) > $maxLength) {
        apiError(422, "$key must be a string no longer than $maxLength characters.");
    }

    return trim($value);
}

function validateMenuItem(mysqli $db, array $body): array
{
    $name = requiredString($body, 'name', 150);
    $description = optionalString($body, 'description', 65535);
    $imagePath = optionalString($body, 'image_path', 255);
    $price = $body['price'] ?? null;
    if (!is_numeric($price) || !is_finite((float)$price) || (float)$price < 0 || (float)$price > 99999999.99) {
        apiError(422, 'price must be between 0 and 99999999.99.');
    }

    $categoryId = $body['category_id'] ?? null;
    if ($categoryId !== null && $categoryId !== '') {
        $categoryId = filter_var($categoryId, FILTER_VALIDATE_INT);
        if ($categoryId === false || $categoryId < 1) {
            apiError(422, 'category_id must be a positive integer or null.');
        }
        $categoryQuery = $db->prepare('SELECT id FROM categories WHERE id = ?');
        $categoryQuery->bind_param('i', $categoryId);
        $categoryQuery->execute();
        $categoryExists = (bool)$categoryQuery->get_result()->fetch_assoc();
        $categoryQuery->close();
        if (!$categoryExists) {
            apiError(422, 'category_id does not identify an existing category.');
        }
    } else {
        $categoryId = null;
    }

    $available = $body['is_available'] ?? 1;
    if (!in_array($available, [0, 1, '0', '1', false, true], true)) {
        apiError(422, 'is_available must be a boolean or 0/1.');
    }

    return [$categoryId, $name, $description, $imagePath, (float)$price, (int)(bool)$available];
}

function normalizeTableNumber($value): string
{
    if (!is_string($value) && !is_int($value)) {
        apiError(422, 'table_number is required and must be a string or integer.');
    }

    $tableNumber = strtoupper(trim((string)$value));
    if (preg_match('/^\d{1,2}$/', $tableNumber)) {
        $tableNumber = 'T' . str_pad($tableNumber, 2, '0', STR_PAD_LEFT);
    }
    if (!preg_match('/^T[A-Z0-9-]{1,19}$/', $tableNumber)) {
        apiError(422, 'table_number has an invalid format.');
    }

    return $tableNumber;
}

function validateOrderNumber($value): string
{
    if (!is_string($value) || !preg_match('/^MG-[A-F0-9]{16}$/', $value)) {
        apiError(422, 'order_number has an invalid format.');
    }

    return $value;
}

function getOrders(mysqli $db, ?int $orderId = null): array
{
    $sql = "
        SELECT o.id, o.order_number, o.table_id, dt.table_number, o.total,
               o.status, o.notes, o.created_at
        FROM orders o
        LEFT JOIN dining_tables dt ON dt.id = o.table_id
    ";
    if ($orderId !== null) {
        $stmt = $db->prepare($sql . ' WHERE o.id = ?');
        $stmt->bind_param('i', $orderId);
        $stmt->execute();
        $orders = $stmt->get_result()->fetch_all(MYSQLI_ASSOC);
        $stmt->close();
    } else {
        $orders = $db->query($sql . ' ORDER BY o.created_at DESC')->fetch_all(MYSQLI_ASSOC);
    }

    if (!$orders) {
        return [];
    }

    $itemsQuery = $db->prepare("
        SELECT id, menu_item_id, item_name, price, quantity
        FROM order_items
        WHERE order_id = ?
        ORDER BY id
    ");
    foreach ($orders as &$order) {
        $id = (int)$order['id'];
        $itemsQuery->bind_param('i', $id);
        $itemsQuery->execute();
        $order['items'] = $itemsQuery->get_result()->fetch_all(MYSQLI_ASSOC);
    }
    unset($order);
    $itemsQuery->close();

    return $orders;
}

function createOrder(mysqli $db, array $body): array
{
    $items = $body['items'] ?? null;
    if (!is_array($items) || !$items || count($items) > 50) {
        apiError(422, 'items must contain between 1 and 50 menu items.');
    }

    $quantities = [];
    foreach ($items as $item) {
        if (!is_array($item)) {
            apiError(422, 'Each order item must be an object.');
        }
        $itemId = filter_var($item['menu_item_id'] ?? null, FILTER_VALIDATE_INT);
        $quantity = filter_var($item['quantity'] ?? null, FILTER_VALIDATE_INT);
        if ($itemId === false || $itemId < 1 || $quantity === false || $quantity < 1 || $quantity > 99) {
            apiError(422, 'Each order item needs a valid menu_item_id and quantity from 1 to 99.');
        }
        $quantities[$itemId] = ($quantities[$itemId] ?? 0) + $quantity;
        if ($quantities[$itemId] > 99) {
            apiError(422, 'The quantity for a menu item cannot exceed 99.');
        }
    }

    $notes = optionalString($body, 'notes', 5000);
    $tableNumber = normalizeTableNumber($body['table_number'] ?? null);

    $db->begin_transaction();
    try {
        $tableQuery = $db->prepare('SELECT id FROM dining_tables WHERE table_number = ?');
        $tableQuery->bind_param('s', $tableNumber);
        $tableQuery->execute();
        $table = $tableQuery->get_result()->fetch_assoc();
        $tableQuery->close();
        if (!$table) {
            apiError(422, 'The selected table does not exist.');
        }

        $menuQuery = $db->prepare("
            SELECT id, name, price
            FROM menu_items
            WHERE id = ? AND is_available = 1
        ");
        $orderLines = [];
        $totalCents = 0;
        foreach ($quantities as $itemId => $quantity) {
            $menuQuery->bind_param('i', $itemId);
            $menuQuery->execute();
            $menuItem = $menuQuery->get_result()->fetch_assoc();
            if (!$menuItem) {
                apiError(422, 'A requested menu item does not exist or is unavailable.');
            }
            $price = (string)$menuItem['price'];
            $totalCents += (int)round((float)$price * 100) * $quantity;
            $orderLines[] = [(int)$menuItem['id'], $menuItem['name'], $price, $quantity];
        }
        $menuQuery->close();

        if ($totalCents > 9999999999) {
            apiError(422, 'The order total exceeds the supported maximum.');
        }

        $orderNumber = 'MG-' . strtoupper(bin2hex(random_bytes(8)));
        $tableId = (int)$table['id'];
        $total = number_format($totalCents / 100, 2, '.', '');
        $orderQuery = $db->prepare("
            INSERT INTO orders (order_number, table_id, total, notes)
            VALUES (?, ?, ?, ?)
        ");
        $orderQuery->bind_param('siss', $orderNumber, $tableId, $total, $notes);
        $orderQuery->execute();
        $orderId = $db->insert_id;
        $orderQuery->close();

        $lineQuery = $db->prepare("
            INSERT INTO order_items (order_id, menu_item_id, item_name, price, quantity)
            VALUES (?, ?, ?, ?, ?)
        ");
        foreach ($orderLines as [$menuItemId, $itemName, $price, $quantity]) {
            $lineQuery->bind_param('iissi', $orderId, $menuItemId, $itemName, $price, $quantity);
            $lineQuery->execute();
        }
        $lineQuery->close();
        $db->commit();

        return [
            'id' => $orderId,
            'order_number' => $orderNumber,
            'table_number' => $tableNumber,
            'total' => $total,
            'status' => 'pending',
        ];
    } catch (Throwable $e) {
        $db->rollback();
        throw $e;
    }
}

function getCustomerOrderHistory(mysqli $db, string $tableNumber, array $orderNumbers): array
{
    if (!$orderNumbers) {
        return [];
    }

    $tableQuery = $db->prepare('SELECT id FROM dining_tables WHERE table_number = ?');
    $tableQuery->bind_param('s', $tableNumber);
    $tableQuery->execute();
    $table = $tableQuery->get_result()->fetch_assoc();
    $tableQuery->close();
    if (!$table) {
        return [];
    }

    $tableId = (int)$table['id'];
    $orderQuery = $db->prepare('SELECT id FROM orders WHERE order_number = ? AND table_id = ?');
    $history = [];
    foreach ($orderNumbers as $orderNumber) {
        $orderQuery->bind_param('si', $orderNumber, $tableId);
        $orderQuery->execute();
        $row = $orderQuery->get_result()->fetch_assoc();
        if ($row) {
            $orders = getOrders($db, (int)$row['id']);
            if ($orders) {
                $history[] = $orders[0];
            }
        }
    }
    $orderQuery->close();

    return $history;
}

function cancelCustomerOrder(mysqli $db, array $body): array
{
    $orderNumber = validateOrderNumber($body['order_number'] ?? null);
    $tableNumber = normalizeTableNumber($body['table_number'] ?? null);

    $stmt = $db->prepare("
        SELECT o.id, o.status
        FROM orders o
        JOIN dining_tables dt ON dt.id = o.table_id
        WHERE o.order_number = ? AND dt.table_number = ?
    ");
    $stmt->bind_param('ss', $orderNumber, $tableNumber);
    $stmt->execute();
    $order = $stmt->get_result()->fetch_assoc();
    $stmt->close();
    if (!$order) {
        apiError(404, 'Order not found for this table.');
    }
    if ($order['status'] !== 'pending') {
        apiError(409, 'Only pending orders can be cancelled.');
    }

    $id = (int)$order['id'];
    $cancel = $db->prepare("UPDATE orders SET status = 'cancelled' WHERE id = ? AND status = 'pending'");
    $cancel->bind_param('i', $id);
    $cancel->execute();
    if ($cancel->affected_rows !== 1) {
        apiError(409, 'This order can no longer be cancelled.');
    }
    $cancel->close();

    return ['order_number' => $orderNumber, 'status' => 'cancelled'];
}

try {
    $db = db();
    $resource = $_GET['resource'] ?? '';
    $method = strtoupper($_SERVER['REQUEST_METHOD'] ?? 'GET');
    $isMenuImageUpload = $resource === 'menu_image' && $method === 'POST';
    $body = in_array($method, ['POST', 'PUT', 'PATCH'], true) && !$isMenuImageUpload
        ? requestBody()
        : [];


    if ($resource === 'bot') {

        $action = $_GET['action'] ?? '';

            /*
        |--------------------------------------------------------------------------
        | DIRECT MODE
        |--------------------------------------------------------------------------
        | ESP32 -> PHP API -> MySQL
        |--------------------------------------------------------------------------
        */

        if (BOT_MODE === 'direct') {

            requireBotKey();

            // Robot heartbeat
            if ($method === 'POST' && $action === 'heartbeat') {

                if ($body !== []) {
                    apiError(422, 'Heartbeat request body must be an empty JSON object.');
                }

                $db->query("
                INSERT INTO bot_status (id, last_seen)
                VALUES (1, UTC_TIMESTAMP())
                ON DUPLICATE KEY UPDATE last_seen = UTC_TIMESTAMP()
            ");

                success([
                    'received' => true,
                    'mode' => 'direct'
                ]);
            }

            // Retrieve next ready order
            if ($method === 'GET' && $action === 'next_ready') {

                $order = $db->query("
                SELECT
                    o.id AS order_id,
                    o.order_number,
                    dt.table_number
                FROM orders o
                JOIN dining_tables dt ON dt.id = o.table_id
                WHERE o.status = 'ready'
                  AND dt.table_number IN ('T01', 'T02', 'T03', 'T04')
                ORDER BY o.created_at, o.id
                LIMIT 1
            ")->fetch_assoc();

                if ($order) {
                    $order['order_id'] = (int)$order['order_id'];
                }

                success([
                    'mode' => 'direct',
                    'mission' => $order ?: null
                ]);
            }

            // Report completed delivery
            if ($method === 'POST' && $action === 'served') {

                $orderId = filter_var(
                    $body['order_id'] ?? null,
                    FILTER_VALIDATE_INT
                );

                if ($orderId === false || $orderId < 1) {
                    apiError(422, 'order_id must be a positive integer.');
                }

                $lookup = $db->prepare("
                SELECT status FROM orders WHERE id = ?
            ");

                $lookup->bind_param('i', $orderId);
                $lookup->execute();

                $order = $lookup->get_result()->fetch_assoc();
                $lookup->close();

                if (!$order) {
                    apiError(404, 'Order not found.');
                }

                if ($order['status'] === 'ready') {

                    $update = $db->prepare("
                    UPDATE orders
                    SET status = 'served'
                    WHERE id = ? AND status = 'ready'
                ");

                    $update->bind_param('i', $orderId);
                    $update->execute();

                    $changed = $update->affected_rows === 1;
                    $update->close();

                    if ($changed) {
                        success([
                            'order_id' => (int)$orderId,
                            'status' => 'served',
                            'mode' => 'direct'
                        ]);
                    }

                    $lookup = $db->prepare("
                    SELECT status FROM orders WHERE id = ?
                ");

                    $lookup->bind_param('i', $orderId);
                    $lookup->execute();

                    $order = $lookup->get_result()->fetch_assoc();
                    $lookup->close();
                }

                if ($order['status'] === 'served') {
                    success([
                        'order_id' => (int)$orderId,
                        'status' => 'served',
                        'mode' => 'direct'
                    ]);
                }

                apiError(
                    409,
                    "Only ready orders can be marked served; current status is '{$order['status']}'."
                );
            }

            apiError(404, 'Unknown direct bot API action.');
        }

            /*
        |--------------------------------------------------------------------------
        | BRIDGE MODE
        |--------------------------------------------------------------------------
        | ESP32 -> Cloudflare Worker
        | PHP -> MySQL
        |--------------------------------------------------------------------------
        */

        if (BOT_MODE === 'bridge') {

            // Prevent direct ESP32 access to MySQL bot endpoints.
            // The ESP32 must use the Worker in bridge mode.

            apiError(
                403,
                'Direct bot API is disabled. Use the Cloudflare Worker.'
            );
        }

        apiError(500, 'Invalid BOT_MODE configuration.');
    }

    if ($resource === 'worker_callback') {
        if ($method !== 'POST') {
            apiError(405, 'Method not allowed.');
        }
        if (BOT_MODE !== 'bridge') {
            apiError(403, 'Worker callbacks are only enabled in bridge mode.');
        }

        $bridgeSecret = $_SERVER['HTTP_X_BRIDGE_SECRET'] ?? '';
        if (!defined('BRIDGE_SECRET') || !is_string(BRIDGE_SECRET) ||
            BRIDGE_SECRET === '' || !is_string($bridgeSecret) ||
            !hash_equals(BRIDGE_SECRET, $bridgeSecret)) {
            apiError(401, 'Invalid or missing Worker bridge secret.');
        }

        $orderId = filter_var($body['order_id'] ?? null, FILTER_VALIDATE_INT);
        if ($orderId === false || $orderId < 1) {
            apiError(422, 'order_id must be a positive integer.');
        }

        $update = $db->prepare("
            UPDATE orders
            SET status = 'served'
            WHERE id = ? AND status = 'ready'
        ");
        $update->bind_param('i', $orderId);
        $update->execute();
        $changed = $update->affected_rows === 1;
        $update->close();

        if (!$changed) {
            $lookup = $db->prepare('SELECT status FROM orders WHERE id = ?');
            $lookup->bind_param('i', $orderId);
            $lookup->execute();
            $order = $lookup->get_result()->fetch_assoc();
            $lookup->close();

            if (!$order) {
                apiError(404, 'Order not found.');
            }
            if ($order['status'] !== 'served') {
                apiError(409, 'Only ready orders can be marked served.');
            }
        }

        success([
            'order_id' => (int)$orderId,
            'status' => 'served',
        ]);
    }


    if ($resource === 'bot_status') {
        requireUser(['admin']);
        if ($method !== 'GET') {
            apiError(405, 'Method not allowed.');
        }

        $status = $db->query("
            SELECT
                DATE_FORMAT(last_seen, '%Y-%m-%dT%H:%i:%sZ') AS last_seen,
                TIMESTAMPDIFF(SECOND, last_seen, UTC_TIMESTAMP()) AS age_seconds
            FROM bot_status
            WHERE id = 1
        ")->fetch_assoc();

        if (!$status) {
            success(['connected' => false, 'last_seen' => null, 'age_seconds' => null]);
        }

        $ageSeconds = (int)$status['age_seconds'];
        success([
            'connected' => $ageSeconds >= 0 && $ageSeconds <= 60,
            'last_seen' => $status['last_seen'],
            'age_seconds' => $ageSeconds,
        ]);
    }

    if ($resource === 'auth') {
        if ($method === 'GET') {
            $user = $_SESSION['user'] ?? null;
            success([
                'user' => $user,
                'csrf_token' => $user ? ($_SESSION['csrf_token'] ?? null) : null,
            ]);
        }
        if ($method !== 'POST') {
            apiError(405, 'Method not allowed.');
        }

        $action = $_GET['action'] ?? 'login';
        if ($action === 'logout') {
            requireUser();
            requireCsrf();
            $_SESSION = [];
            session_destroy();
            success(['message' => 'Logged out.']);
        }
        if ($action !== 'login') {
            apiError(404, 'Unknown authentication action.');
        }

        $username = requiredString($body, 'username', 50);
        $password = $body['password'] ?? null;
        if (!is_string($password) || $password === '') {
            apiError(422, 'password is required.');
        }

        $stmt = $db->prepare('SELECT id, name, username, password_hash, role FROM users WHERE username = ?');
        $stmt->bind_param('s', $username);
        $stmt->execute();
        $account = $stmt->get_result()->fetch_assoc();
        $stmt->close();
        if (!$account || !password_verify($password, $account['password_hash'])) {
            apiError(401, 'Invalid username or password.');
        }

        session_regenerate_id(true);
        $_SESSION['user'] = [
            'id' => (int)$account['id'],
            'name' => $account['name'],
            'username' => $account['username'],
            'role' => $account['role'],
        ];
        $_SESSION['csrf_token'] = bin2hex(random_bytes(32));
        success([
            'user' => $_SESSION['user'],
            'csrf_token' => $_SESSION['csrf_token'],
        ]);
    }

    if ($resource === 'menu' && $method === 'GET') {
        $result = $db->query("
            SELECT mi.id, mi.name, c.name AS category, mi.description,
                   mi.image_path, mi.price, mi.is_available
            FROM menu_items mi
            LEFT JOIN categories c ON c.id = mi.category_id
            WHERE mi.is_available = 1
            ORDER BY c.name, mi.name
        ");
        success($result->fetch_all(MYSQLI_ASSOC));
    }

    if ($resource === 'orders' && $method === 'GET' && ($_GET['action'] ?? '') === 'history') {
        $tableNumber = normalizeTableNumber($_GET['table_number'] ?? null);
        $rawOrderNumbers = $_GET['order_numbers'] ?? '';
        if (!is_string($rawOrderNumbers)) {
            apiError(422, 'order_numbers must be a comma-separated list.');
        }
        $orderNumbers = $rawOrderNumbers === '' ? [] : array_values(array_unique(explode(',', $rawOrderNumbers)));
        if (count($orderNumbers) > 50) {
            apiError(422, 'Order history is limited to 50 orders.');
        }
        foreach ($orderNumbers as $orderNumber) {
            validateOrderNumber($orderNumber);
        }
        success(getCustomerOrderHistory($db, $tableNumber, $orderNumbers));
    }

    if ($resource === 'orders' && $method === 'POST' && ($_GET['action'] ?? '') === 'cancel') {
        success(cancelCustomerOrder($db, $body));
    }

    if ($resource === 'orders' && $method === 'POST') {
        success(createOrder($db, $body), 201);
    }

    if ($resource === 'categories') {
        if ($method === 'GET') {
            $result = $db->query('SELECT id, name FROM categories ORDER BY name');
            success($result->fetch_all(MYSQLI_ASSOC));
        }
        requireUser(['admin']);
        requireCsrf();
        if ($method === 'POST') {
            $name = requiredString($body, 'name', 100);
            $stmt = $db->prepare('INSERT INTO categories (name) VALUES (?)');
            $stmt->bind_param('s', $name);
            $stmt->execute();
            success(['id' => $db->insert_id, 'name' => $name], 201);
        }
        $id = requireId();
        if ($method === 'PUT' || $method === 'PATCH') {
            $name = requiredString($body, 'name', 100);
            $stmt = $db->prepare('UPDATE categories SET name = ? WHERE id = ?');
            $stmt->bind_param('si', $name, $id);
            $stmt->execute();
            if ($stmt->affected_rows === 0 && !$db->query("SELECT id FROM categories WHERE id = $id")->num_rows) {
                apiError(404, 'Category not found.');
            }
            success(['id' => $id, 'name' => $name]);
        }
        if ($method === 'DELETE') {
            $stmt = $db->prepare('DELETE FROM categories WHERE id = ?');
            $stmt->bind_param('i', $id);
            $stmt->execute();
            if ($stmt->affected_rows === 0) {
                apiError(404, 'Category not found.');
            }
            success(['deleted' => true]);
        }
    }

    if ($resource === 'menu_image') {
        if ($method !== 'POST') {
            apiError(405, 'Menu images can only be uploaded with POST.');
        }
        requireUser(['admin']);
        requireCsrf();

        $file = $_FILES['image'] ?? null;
        if (!is_array($file) || !isset($file['error']) || is_array($file['error'])) {
            apiError(422, 'Select an image to upload.');
        }
        $uploadError = (int)$file['error'];
        if ($uploadError !== UPLOAD_ERR_OK) {
            if ($uploadError === UPLOAD_ERR_INI_SIZE || $uploadError === UPLOAD_ERR_FORM_SIZE) {
                apiError(413, 'Image files must be 5 MB or smaller.');
            }
            if ($uploadError === UPLOAD_ERR_NO_FILE) {
                apiError(422, 'Select an image to upload.');
            }
            if ($uploadError === UPLOAD_ERR_NO_TMP_DIR || $uploadError === UPLOAD_ERR_CANT_WRITE) {
                error_log('PHP could not prepare the uploaded menu image.');
                apiError(500, 'The server could not receive the image upload.');
            }
            apiError(400, 'The image upload did not complete.');
        }

        $temporaryPath = $file['tmp_name'] ?? '';
        if (!is_string($temporaryPath) || !is_uploaded_file($temporaryPath)) {
            apiError(400, 'The uploaded image is invalid.');
        }
        $fileSize = filesize($temporaryPath);
        if ($fileSize === false || $fileSize < 1) {
            apiError(422, 'The uploaded image is empty or invalid.');
        }
        if ($fileSize > 5 * 1024 * 1024) {
            apiError(413, 'Image files must be 5 MB or smaller.');
        }

        $imageInfo = @getimagesize($temporaryPath);
        $fileInfo = new finfo(FILEINFO_MIME_TYPE);
        $mimeType = $fileInfo->file($temporaryPath);
        $extensions = [
            'image/jpeg' => 'jpg',
            'image/png' => 'png',
            'image/gif' => 'gif',
            'image/webp' => 'webp',
        ];
        if (
            $imageInfo === false ||
            !isset($extensions[$mimeType]) ||
            ($imageInfo['mime'] ?? '') !== $mimeType
        ) {
            apiError(422, 'Upload a valid JPEG, PNG, GIF, or WebP image.');
        }
        if (
            $imageInfo[0] > 6000 ||
            $imageInfo[1] > 6000 ||
            ($imageInfo[0] * $imageInfo[1]) > 30000000
        ) {
            apiError(422, 'Image dimensions must not exceed 6000 pixels per side or 30 megapixels.');
        }

        $uploadDirectory = dirname(__DIR__) . DIRECTORY_SEPARATOR . 'uploads';
        if (!is_dir($uploadDirectory) &&
            !mkdir($uploadDirectory, 0755, true) &&
            !is_dir($uploadDirectory)) {
            error_log('The menu image upload directory could not be created.');
            apiError(500, 'The server could not prepare image storage.');
        }
        if (!is_writable($uploadDirectory)) {
            error_log('The menu image upload directory is not writable.');
            apiError(500, 'The server cannot save uploaded images.');
        }

        $filename = 'menu_' . bin2hex(random_bytes(16)) . '.' . $extensions[$mimeType];
        $destination = $uploadDirectory . DIRECTORY_SEPARATOR . $filename;
        if (!move_uploaded_file($temporaryPath, $destination)) {
            error_log('The uploaded menu image could not be moved into storage.');
            apiError(500, 'The server could not save the uploaded image.');
        }

        success(['image_path' => 'uploads/' . $filename], 201);
    }

    if ($resource === 'menu_items') {
        if ($method === 'GET') {
            requireUser(['admin']);
            $id = isset($_GET['id']) ? requireId() : null;
            if ($id === null) {
                $result = $db->query("
                    SELECT mi.id, mi.category_id, c.name AS category, mi.name,
                           mi.description, mi.image_path, mi.price, mi.is_available
                    FROM menu_items mi LEFT JOIN categories c ON c.id = mi.category_id
                    ORDER BY mi.name
                ");
                success($result->fetch_all(MYSQLI_ASSOC));
            }
            $stmt = $db->prepare("
                SELECT id, category_id, name, description, image_path, price, is_available
                FROM menu_items WHERE id = ?
            ");
            $stmt->bind_param('i', $id);
            $stmt->execute();
            $item = $stmt->get_result()->fetch_assoc();
            if (!$item) {
                apiError(404, 'Menu item not found.');
            }
            success($item);
        }

        requireUser(['admin']);
        requireCsrf();
        if ($method === 'POST') {
            [$categoryId, $name, $description, $imagePath, $price, $available] = validateMenuItem($db, $body);
            $stmt = $db->prepare("
                INSERT INTO menu_items (category_id, name, description, image_path, price, is_available)
                VALUES (?, ?, ?, ?, ?, ?)
            ");
            $stmt->bind_param('isssdi', $categoryId, $name, $description, $imagePath, $price, $available);
            $stmt->execute();
            success(['id' => $db->insert_id], 201);
        }
        $id = requireId();
        if ($method === 'PUT' || $method === 'PATCH') {
            [$categoryId, $name, $description, $imagePath, $price, $available] = validateMenuItem($db, $body);
            $stmt = $db->prepare("
                UPDATE menu_items
                SET category_id = ?, name = ?, description = ?, image_path = ?, price = ?, is_available = ?
                WHERE id = ?
            ");
            $stmt->bind_param('isssdii', $categoryId, $name, $description, $imagePath, $price, $available, $id);
            $stmt->execute();
            if ($stmt->affected_rows === 0 && !$db->query("SELECT id FROM menu_items WHERE id = $id")->num_rows) {
                apiError(404, 'Menu item not found.');
            }
            success(['id' => $id]);
        }
        if ($method === 'DELETE') {
            $stmt = $db->prepare('DELETE FROM menu_items WHERE id = ?');
            $stmt->bind_param('i', $id);
            $stmt->execute();
            if ($stmt->affected_rows === 0) {
                apiError(404, 'Menu item not found.');
            }
            success(['deleted' => true]);
        }
    }

    if ($resource === 'dining_tables') {
        if ($method === 'GET') {
            $result = $db->query('SELECT id, table_number FROM dining_tables ORDER BY table_number');
            success($result->fetch_all(MYSQLI_ASSOC));
        }
        requireUser(['admin']);
        requireCsrf();
        if ($method === 'POST') {
            $tableNumber = strtoupper(requiredString($body, 'table_number', 20));
            $stmt = $db->prepare('INSERT INTO dining_tables (table_number) VALUES (?)');
            $stmt->bind_param('s', $tableNumber);
            $stmt->execute();
            success(['id' => $db->insert_id, 'table_number' => $tableNumber], 201);
        }
        $id = requireId();
        if ($method === 'PUT' || $method === 'PATCH') {
            $tableNumber = strtoupper(requiredString($body, 'table_number', 20));
            $stmt = $db->prepare('UPDATE dining_tables SET table_number = ? WHERE id = ?');
            $stmt->bind_param('si', $tableNumber, $id);
            $stmt->execute();
            if ($stmt->affected_rows === 0 && !$db->query("SELECT id FROM dining_tables WHERE id = $id")->num_rows) {
                apiError(404, 'Dining table not found.');
            }
            success(['id' => $id, 'table_number' => $tableNumber]);
        }
        if ($method === 'DELETE') {
            $stmt = $db->prepare('DELETE FROM dining_tables WHERE id = ?');
            $stmt->bind_param('i', $id);
            $stmt->execute();
            if ($stmt->affected_rows === 0) {
                apiError(404, 'Dining table not found.');
            }
            success(['deleted' => true]);
        }
    }

    if ($resource === 'orders') {
        requireUser(['admin', 'staff']);
        header('X-Bot-Mode: ' . BOT_MODE);
        if (BOT_MODE === 'bridge' && defined('WORKER_URL')) {
            header('X-Worker-URL: ' . rawurlencode(rtrim(WORKER_URL, '/')));
        }
        if ($method === 'GET') {
            $id = isset($_GET['id']) ? requireId() : null;
            $orders = getOrders($db, $id);
            if ($id !== null && !$orders) {
                apiError(404, 'Order not found.');
            }
            success($id === null ? $orders : $orders[0]);
        }
        requireCsrf();
        $id = requireId();
        if ($method === 'PATCH' || $method === 'PUT') {
            $status = $body['status'] ?? null;
            $validStatuses = ['pending', 'preparing', 'ready', 'served', 'cancelled'];
            if (!is_string($status) || !in_array($status, $validStatuses, true)) {
                apiError(422, 'status must be pending, preparing, ready, served, or cancelled.');
            }

            $bridgeMission = null;
            if (BOT_MODE === 'bridge' && $status === 'ready') {
                if (!defined('WORKER_URL') || WORKER_URL === '') {
                    apiError(503, 'Cloudflare Worker URL is not configured.');
                }
                $missionQuery = $db->prepare("
                    SELECT o.order_number, dt.table_number
                    FROM orders o
                    JOIN dining_tables dt ON dt.id = o.table_id
                    WHERE o.id = ?
                ");
                $missionQuery->bind_param('i', $id);
                $missionQuery->execute();
                $bridgeMission = $missionQuery->get_result()->fetch_assoc();
                $missionQuery->close();
                if (!$bridgeMission) {
                    apiError(404, 'Order not found.');
                }
                if (!in_array($bridgeMission['table_number'], ['T01', 'T02', 'T03', 'T04'], true)) {
                    apiError(422, 'The Worker bridge only supports robot tables T01-T04.');
                }
            }

            $stmt = $db->prepare('UPDATE orders SET status = ? WHERE id = ?');
            $stmt->bind_param('si', $status, $id);
            $stmt->execute();
            if ($stmt->affected_rows === 0 && !$db->query("SELECT id FROM orders WHERE id = $id")->num_rows) {
                apiError(404, 'Order not found.');
            }

            $response = ['id' => $id, 'status' => $status];
            if ($bridgeMission !== null) {
                $response['workerDispatch'] = [
                    'url' => rtrim(WORKER_URL, '/') . '/internal/enqueue',
                    'payload' => [
                        'order_id' => (string)$id,
                        'order_number' => (string)$bridgeMission['order_number'],
                        'table_number' => (int)substr((string)$bridgeMission['table_number'], 1),
                    ],
                ];
            }
            success($response);
        }
        if ($method === 'DELETE') {
            requireUser(['admin']);
            $stmt = $db->prepare('DELETE FROM orders WHERE id = ?');
            $stmt->bind_param('i', $id);
            $stmt->execute();
            if ($stmt->affected_rows === 0) {
                apiError(404, 'Order not found.');
            }
            success(['deleted' => true]);
        }
    }

    if ($resource === 'users') {
        requireUser(['admin']);
        if ($method === 'GET') {
            $id = isset($_GET['id']) ? requireId() : null;
            if ($id === null) {
                $result = $db->query('SELECT id, name, username, role, created_at FROM users ORDER BY id');
                success($result->fetch_all(MYSQLI_ASSOC));
            }
            $stmt = $db->prepare('SELECT id, name, username, role, created_at FROM users WHERE id = ?');
            $stmt->bind_param('i', $id);
            $stmt->execute();
            $user = $stmt->get_result()->fetch_assoc();
            if (!$user) {
                apiError(404, 'User not found.');
            }
            success($user);
        }
        requireCsrf();
        if ($method === 'POST') {
            $name = requiredString($body, 'name', 100);
            $username = requiredString($body, 'username', 50);
            $password = $body['password'] ?? null;
            $role = $body['role'] ?? 'staff';
            if (!is_string($password) || strlen($password) < 8) {
                apiError(422, 'password must contain at least 8 characters.');
            }
            if (!in_array($role, ['admin', 'staff'], true)) {
                apiError(422, 'role must be admin or staff.');
            }
            $hash = password_hash($password, PASSWORD_DEFAULT);
            $stmt = $db->prepare('INSERT INTO users (name, username, password_hash, role) VALUES (?, ?, ?, ?)');
            $stmt->bind_param('ssss', $name, $username, $hash, $role);
            $stmt->execute();
            success(['id' => $db->insert_id], 201);
        }
        $id = requireId();
        if ($method === 'PUT' || $method === 'PATCH') {
            $name = requiredString($body, 'name', 100);
            $username = requiredString($body, 'username', 50);
            $role = $body['role'] ?? null;
            if (!in_array($role, ['admin', 'staff'], true)) {
                apiError(422, 'role must be admin or staff.');
            }
            if ($role === 'staff') {
                $existing = $db->prepare('SELECT role FROM users WHERE id = ?');
                $existing->bind_param('i', $id);
                $existing->execute();
                $currentUser = $existing->get_result()->fetch_assoc();
                $existing->close();
                if (!$currentUser) {
                    apiError(404, 'User not found.');
                }
                if ($currentUser['role'] === 'admin') {
                    $admins = $db->query("SELECT COUNT(*) AS admin_count FROM users WHERE role = 'admin'")->fetch_assoc();
                    if ((int)$admins['admin_count'] <= 1) {
                        apiError(409, 'The last administrator account cannot be changed to staff.');
                    }
                }
            }
            $password = $body['password'] ?? '';
            if ($password !== '' && (!is_string($password) || strlen($password) < 8)) {
                apiError(422, 'password must contain at least 8 characters.');
            }
            if ($password === '') {
                $stmt = $db->prepare('UPDATE users SET name = ?, username = ?, role = ? WHERE id = ?');
                $stmt->bind_param('sssi', $name, $username, $role, $id);
            } else {
                $hash = password_hash($password, PASSWORD_DEFAULT);
                $stmt = $db->prepare('UPDATE users SET name = ?, username = ?, role = ?, password_hash = ? WHERE id = ?');
                $stmt->bind_param('ssssi', $name, $username, $role, $hash, $id);
            }
            $stmt->execute();
            if ($stmt->affected_rows === 0 && !$db->query("SELECT id FROM users WHERE id = $id")->num_rows) {
                apiError(404, 'User not found.');
            }
            success(['id' => $id]);
        }
        if ($method === 'DELETE') {
            $id = requireId();
            if ($id === (int)$_SESSION['user']['id']) {
                apiError(409, 'You cannot delete the account currently signed in.');
            }
            $existing = $db->prepare('SELECT role FROM users WHERE id = ?');
            $existing->bind_param('i', $id);
            $existing->execute();
            $target = $existing->get_result()->fetch_assoc();
            $existing->close();
            if (!$target) {
                apiError(404, 'User not found.');
            }
            if ($target['role'] === 'admin') {
                $admins = $db->query("SELECT COUNT(*) AS admin_count FROM users WHERE role = 'admin'")->fetch_assoc();
                if ((int)$admins['admin_count'] <= 1) {
                    apiError(409, 'The last administrator account cannot be deleted.');
                }
            }
            $stmt = $db->prepare('DELETE FROM users WHERE id = ?');
            $stmt->bind_param('i', $id);
            $stmt->execute();
            success(['deleted' => true]);
        }
    }

    apiError(404, 'Unknown API resource.');
} catch (ApiException $e) {
    respond($e->status, ['error' => ['message' => $e->getMessage()]]);
} catch (mysqli_sql_exception $e) {
    error_log('Mitho Ghar API database error: ' . $e->getMessage());
    if ((int)$e->getCode() === 1062) {
        respond(409, ['error' => ['message' => 'A record with the same unique value already exists.']]);
    }
    if (in_array((int)$e->getCode(), [1048, 1264, 1406, 1452], true)) {
        respond(422, ['error' => ['message' => 'The submitted values do not satisfy the database constraints.']]);
    }
    respond(500, ['error' => ['message' => 'A database operation failed. Check the submitted values and database configuration.']]);
} catch (Throwable $e) {
    error_log('Mitho Ghar API error: ' . $e->getMessage());
    respond(500, ['error' => ['message' => 'An unexpected server error occurred.']]);
}
