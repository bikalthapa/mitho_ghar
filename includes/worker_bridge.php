<?php

require_once __DIR__ . '/../config/database.php';

function workerBridgeRequest(string $path, string $method = 'GET', ?array $payload = null): array
{
    if (!defined('WORKER_URL') || !defined('BRIDGE_SECRET') ||
        WORKER_URL === '' || BRIDGE_SECRET === '') {
        apiError(503, 'Cloudflare Worker bridge configuration is incomplete.');
    }
    if (!function_exists('curl_init')) {
        apiError(503, 'The PHP cURL extension is required for Worker bridge mode.');
    }

    $headers = [
        'Accept: application/json',
        'X-Bridge-Secret: ' . BRIDGE_SECRET,
    ];
    $options = [
        CURLOPT_CUSTOMREQUEST => $method,
        CURLOPT_RETURNTRANSFER => true,
        CURLOPT_HTTPHEADER => $headers,
        CURLOPT_CONNECTTIMEOUT => 10,
        CURLOPT_TIMEOUT => 20,
        CURLOPT_SSL_VERIFYPEER => true,
        CURLOPT_SSL_VERIFYHOST => 2,
    ];

    if ($payload !== null) {
        $body = json_encode($payload);
        if ($body === false) {
            apiError(500, 'Could not encode the Cloudflare Worker request.');
        }
        $options[CURLOPT_HTTPHEADER][] = 'Content-Type: application/json';
        $options[CURLOPT_POSTFIELDS] = $body;
    }

    $ch = curl_init(rtrim(WORKER_URL, '/') . $path);
    if ($ch === false) {
        apiError(502, 'Could not initialize the Cloudflare Worker request.');
    }
    curl_setopt_array($ch, $options);
    $response = curl_exec($ch);
    $httpCode = (int)curl_getinfo($ch, CURLINFO_HTTP_CODE);
    $curlError = curl_error($ch);
    curl_close($ch);

    if ($response === false) {
        error_log('Cloudflare Worker request failed: ' . $curlError);
        $curlError = preg_replace('/[\x00-\x1F\x7F]/', ' ', $curlError);
        apiError(502, 'Could not reach the Cloudflare Worker: ' . substr($curlError, 0, 180));
    }

    $result = json_decode($response, true);
    if ($httpCode < 200 || $httpCode >= 300 ||
        !is_array($result) || empty($result['ok'])) {
        error_log('Cloudflare Worker returned HTTP ' . $httpCode . ': ' . substr($response, 0, 512));
        $workerMessage = null;
        if (is_array($result)) {
            $workerError = $result['error'] ?? null;
            if (is_array($workerError)) {
                $workerMessage = $workerError['message'] ?? null;
            } elseif (is_string($workerError)) {
                $workerMessage = $workerError;
            } else {
                $workerMessage = $result['message'] ?? null;
            }
        }
        if (!is_string($workerMessage) || $workerMessage === '') {
            $workerMessage = 'request rejected or failed';
        }
        $workerMessage = preg_replace('/[\x00-\x1F\x7F]/', ' ', $workerMessage);
        apiError(
            502,
            'Cloudflare Worker HTTP ' . $httpCode . ': ' . substr($workerMessage, 0, 160)
        );
    }

    return $result;
}

function enqueueRobotMission(int $orderId, string $orderNumber, int $tableNumber): array
{
    return workerBridgeRequest('/internal/enqueue', 'POST', [
        'order_id' => (string)$orderId,
        'order_number' => $orderNumber,
        'table_number' => $tableNumber,
    ]);
}

function syncCompletedRobotMissions(mysqli $db): int
{
    $result = workerBridgeRequest('/internal/completed?limit=50');
    $missions = $result['missions'] ?? null;
    if (!is_array($missions)) {
        apiError(502, 'The Cloudflare Worker returned an invalid completed-missions response.');
    }

    $acknowledgedIds = [];
    foreach ($missions as $mission) {
        if (!is_array($mission) ||
            !isset($mission['id'], $mission['order_id']) ||
            !is_string($mission['id']) ||
            !is_numeric($mission['order_id']) ||
            (string)($mission['status'] ?? '') !== 'served') {
            apiError(502, 'The Cloudflare Worker returned an invalid completed mission.');
        }

        $workerMissionId = $mission['id'];
        $orderId = filter_var($mission['order_id'], FILTER_VALIDATE_INT);
        if ($workerMissionId === '' || strlen($workerMissionId) > 64 ||
            $orderId === false || $orderId < 1) {
            apiError(502, 'The Cloudflare Worker returned an invalid completed mission.');
        }

        $lookup = $db->prepare('SELECT status FROM orders WHERE id = ?');
        $lookup->bind_param('i', $orderId);
        $lookup->execute();
        $order = $lookup->get_result()->fetch_assoc();
        $lookup->close();
        if (!$order) {
            apiError(409, 'A completed Worker mission refers to an order that no longer exists.');
        }

        if ($order['status'] === 'ready') {
            $update = $db->prepare("UPDATE orders SET status = 'served' WHERE id = ? AND status = 'ready'");
            $update->bind_param('i', $orderId);
            $update->execute();
            $updated = $update->affected_rows === 1;
            $update->close();
            if (!$updated) {
                apiError(409, 'An order changed while its Worker completion was being synchronized.');
            }
        } elseif ($order['status'] !== 'served') {
            apiError(409, 'A completed Worker mission belongs to an order that is not ready or served.');
        }

        $acknowledgedIds[] = $workerMissionId;
    }

    if ($acknowledgedIds) {
        workerBridgeRequest('/internal/ack', 'POST', ['ids' => $acknowledgedIds]);
    }

    return count($acknowledgedIds);
}
