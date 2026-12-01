<?php
declare(strict_types=1);

use chillerlan\QRCode\QRCode;
use chillerlan\QRCode\QROptions;

session_set_cookie_params([
    'httponly' => true,
    'secure' => !empty($_SERVER['HTTPS']) && $_SERVER['HTTPS'] !== 'off',
    'samesite' => 'Lax',
]);
session_start();

header('Cache-Control: private, no-store');
header('X-Content-Type-Options: nosniff');

function qrError(int $status, string $message): void
{
    http_response_code($status);
    header('Content-Type: application/json; charset=utf-8');
    echo json_encode(['error' => ['message' => $message]]);
    exit;
}

if (($_SESSION['user']['role'] ?? '') !== 'admin') {
    qrError(401, 'Administrator sign-in is required to view table QR codes.');
}

try {
    require_once __DIR__ . '/../vendor/autoload.php';
    require_once __DIR__ . '/../config/database.php';

    mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);

    $tableInput = $_GET['table_number'] ?? '';
    if (!is_string($tableInput)) {
        qrError(422, 'A valid table_number is required.');
    }

    $tableNumber = strtoupper(trim($tableInput));
    if (!preg_match('/^T[A-Z0-9-]{1,19}$/', $tableNumber)) {
        qrError(422, 'A valid table_number is required.');
    }

    $db = db();
    $stmt = $db->prepare('SELECT table_number FROM dining_tables WHERE table_number = ?');
    $stmt->bind_param('s', $tableNumber);
    $stmt->execute();
    $table = $stmt->get_result()->fetch_assoc();
    $stmt->close();
    $db->close();
    if (!$table) {
        qrError(404, 'Dining table not found.');
    }

    $host = $_SERVER['HTTP_HOST'] ?? '';
    if (!preg_match('/^(?:[A-Z0-9.-]+(?::\d{1,5})?|\[[0-9A-F:]+\](?::\d{1,5})?)$/i', $host)) {
        qrError(400, 'The current host cannot be used to create a QR link.');
    }

    $scheme = !empty($_SERVER['HTTPS']) && $_SERVER['HTTPS'] !== 'off' ? 'https' : 'http';
    $scriptPath = rawurldecode(str_replace('\\', '/', $_SERVER['SCRIPT_NAME'] ?? '/api/qr.php'));
    $appPath = dirname(dirname($scriptPath));
    if ($appPath === '/' || $appPath === '.') {
        $appPath = '';
    } else {
        $segments = array_map('rawurlencode', explode('/', trim($appPath, '/')));
        $appPath = '/' . implode('/', $segments);
    }
    $menuUrl = $scheme . '://' . $host . $appPath . '/index.html?table=' . rawurlencode($table['table_number']);

    $options = new QROptions([
        'outputType' => QRCode::OUTPUT_MARKUP_SVG,
        'outputBase64' => false,
        'svgAddXmlHeader' => false,
        'scale' => 8,
        'quietzoneSize' => 4,
    ]);
    $svg = (new QRCode($options))->render($menuUrl);

    header('Content-Type: image/svg+xml; charset=utf-8');
    echo $svg;
} catch (mysqli_sql_exception $e) {
    error_log('Mitho Ghar QR database error: ' . $e->getMessage());
    qrError(500, 'Could not load the table for its QR code.');
} catch (Throwable $e) {
    error_log('Mitho Ghar QR generation error: ' . $e->getMessage());
    qrError(500, 'Could not generate the QR code.');
}
