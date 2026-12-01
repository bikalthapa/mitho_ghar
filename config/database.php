<?php
define('DB_HOST', 'localhost');
define('DB_USER', 'root');
define('DB_PASS', '');
define('DB_NAME', 'mitho_ghar');

// Set these values before running install.php.
define('INSTALL_ADMIN_NAME', '');
define('INSTALL_ADMIN_USERNAME', '');
define('INSTALL_ADMIN_PASSWORD', '');

function db(): mysqli {
    $conn = new mysqli(DB_HOST, DB_USER, DB_PASS, DB_NAME);
    $conn->set_charset('utf8mb4');
    return $conn;
}
