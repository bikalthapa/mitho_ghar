
<?php

require_once __DIR__ . '/config/database.php';

mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);

$db = new mysqli(DB_HOST, DB_USER, DB_PASS, DB_NAME);
$db->set_charset('utf8mb4');

$uploadDir = __DIR__ . '/uploads';

if (!is_dir($uploadDir)) {
    mkdir($uploadDir, 0755, true);
}

$logDir = __DIR__ . '/logs';

if (!is_dir($logDir)) {
    mkdir($logDir, 0755, true);
}

$logFile = $logDir . '/image_download.log';

function logMessage($status, $message)
{
    global $logFile;

    $line = '[' . date('Y-m-d H:i:s') . '] [' .
        $status . '] ' . $message . PHP_EOL;

    file_put_contents($logFile, $line, FILE_APPEND | LOCK_EX);

    echo htmlspecialchars($line, ENT_QUOTES, 'UTF-8') . "<br>";
}

// Failed menu item IDs
$failedIds = [1, 5, 17, 25];

$stmt = $db->prepare("
    SELECT id, name, image_path
    FROM menu_items
    WHERE id = ?
");

$update = $db->prepare("
    UPDATE menu_items
    SET image_path = ?
    WHERE id = ?
");

foreach ($failedIds as $id) {

    $stmt->bind_param('i', $id);
    $stmt->execute();

    $item = $stmt->get_result()->fetch_assoc();

    if (!$item) {
        logMessage('FAILED', "ID={$id} | Menu item not found");
        continue;
    }

    $name = $item['name'];
    $url = trim($item['image_path']);

    if (!filter_var($url, FILTER_VALIDATE_URL)) {
        logMessage('FAILED', "ID={$id} | {$name} | Invalid image URL");
        continue;
    }

    $parsed = parse_url($url);

    if (
        ($parsed['scheme'] ?? '') !== 'https' ||
        strtolower($parsed['host'] ?? '') !== 'images.unsplash.com'
    ) {
        logMessage('FAILED', "ID={$id} | {$name} | Invalid image host");
        continue;
    }

    // Download image
    $ch = curl_init($url);

    curl_setopt_array($ch, [
        CURLOPT_RETURNTRANSFER => true,
        CURLOPT_FOLLOWLOCATION => false,
        CURLOPT_CONNECTTIMEOUT => 15,
        CURLOPT_TIMEOUT => 30,
        CURLOPT_SSL_VERIFYPEER => true,
        CURLOPT_SSL_VERIFYHOST => 2,
        CURLOPT_USERAGENT => 'MithoGhar-ImageDownloader/1.0',
        CURLOPT_HTTPHEADER => ['Accept: image/jpeg,image/png,image/webp'],
        CURLOPT_MAXFILESIZE => 10 * 1024 * 1024
    ]);

    $data = curl_exec($ch);
    $httpCode = curl_getinfo($ch, CURLINFO_HTTP_CODE);
    $contentType = curl_getinfo($ch, CURLINFO_CONTENT_TYPE);

    $curlError = curl_error($ch);

    curl_close($ch);

    if ($data === false || $httpCode !== 200) {
        logMessage(
            'FAILED',
            "ID={$id} | {$name} | HTTP={$httpCode} | {$curlError}"
        );
        continue;
    }

    // Validate actual image content
    $imageInfo = @getimagesizefromstring($data);

    if (
        $imageInfo === false ||
        !in_array($imageInfo['mime'], [
            'image/jpeg',
            'image/png',
            'image/webp',
            'image/gif'
        ], true) ||
        !str_starts_with((string)$contentType, 'image/')
    ) {
        logMessage('FAILED', "ID={$id} | {$name} | Invalid image data");
        continue;
    }

    // Convert all supported formats to JPEG
    if (!function_exists('imagecreatefromstring') ||
        !function_exists('imagejpeg')) {
        logMessage('FAILED', "ID={$id} | GD extension is required");
        continue;
    }

    $image = @imagecreatefromstring($data);

    if ($image === false) {
        logMessage('FAILED', "ID={$id} | {$name} | Image conversion failed");
        continue;
    }

    // Preserve transparency on a white background
    $width = imagesx($image);
    $height = imagesy($image);

    $jpeg = imagecreatetruecolor($width, $height);
    $white = imagecolorallocate($jpeg, 255, 255, 255);

    imagefill($jpeg, 0, 0, $white);
    imagecopy($jpeg, $image, 0, 0, 0, 0, $width, $height);

    $filename = "menu_{$id}.jpg";
    $absolutePath = $uploadDir . '/' . $filename;
    $localPath = 'uploads/' . $filename;

    $tempPath = $absolutePath . '.tmp';

    $saved = imagejpeg($jpeg, $tempPath, 90);

    imagedestroy($image);
    imagedestroy($jpeg);

    if (!$saved || !rename($tempPath, $absolutePath)) {
        @unlink($tempPath);
        logMessage('FAILED', "ID={$id} | {$name} | Could not save JPEG");
        continue;
    }

    // Update database only after successful save
    try {
        $update->bind_param('si', $localPath, $id);
        $update->execute();

        logMessage(
            'SUCCESS',
            "ID={$id} | {$name} | Saved: {$localPath}"
        );

    } catch (Throwable $e) {
        @unlink($absolutePath);

        logMessage(
            'FAILED',
            "ID={$id} | {$name} | Database error: {$e->getMessage()}"
        );
    }
}

$stmt->close();
$update->close();
$db->close();

echo "<br><strong>Image download process completed.</strong>";

?>
