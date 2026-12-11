<?php
define('DB_HOST', 'localhost');
define('DB_USER', 'root');
define('DB_PASS', '');
define('DB_NAME', 'mitho_ghar');

// Set the same secret in the ESP32 firmware's BOT_KEY setting.
define('BOT_KEY', 'a1b2c3d4e5f6g7h8');

// Set these values before running install.php.
define('INSTALL_ADMIN_NAME', '');
define('INSTALL_ADMIN_USERNAME', '');
define('INSTALL_ADMIN_PASSWORD', '');

function db(): mysqli {
    $conn = new mysqli(DB_HOST, DB_USER, DB_PASS, DB_NAME);
    $conn->set_charset('utf8mb4');
    return $conn;
}
