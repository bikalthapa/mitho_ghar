<?php
declare(strict_types=1);

define('CONFIG_FILE', __DIR__ . '/config/database.php');

$error = '';
$success = '';
$installed = false;

try {
    if (!is_file(CONFIG_FILE)) {
        throw new RuntimeException('Create config/database.php and configure the database and administrator settings.');
    }

    require_once CONFIG_FILE;

    foreach (['DB_HOST', 'DB_USER', 'DB_PASS', 'DB_NAME', 'INSTALL_ADMIN_NAME', 'INSTALL_ADMIN_USERNAME', 'INSTALL_ADMIN_PASSWORD'] as $setting) {
        if (!defined($setting)) {
            throw new RuntimeException('Missing ' . $setting . ' in config/database.php.');
        }
    }

    if (!is_string(DB_NAME) || trim(DB_NAME) === '' || strlen(DB_NAME) > 64 || strpos(DB_NAME, "\0") !== false) {
        throw new RuntimeException('Set DB_NAME in config/database.php to a valid database name (1-64 characters).');
    }

    if (trim(INSTALL_ADMIN_NAME) === '' || trim(INSTALL_ADMIN_USERNAME) === '') {
        throw new RuntimeException('Set INSTALL_ADMIN_NAME and INSTALL_ADMIN_USERNAME in config/database.php.');
    }

    if (strlen(INSTALL_ADMIN_PASSWORD) < 8) {
        throw new RuntimeException('Set INSTALL_ADMIN_PASSWORD to at least 8 characters in config/database.php.');
    }

    mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);
    $db = new mysqli(DB_HOST, DB_USER, DB_PASS);
    $db->set_charset('utf8mb4');

    $check = $db->prepare("
        SELECT COUNT(*) AS table_count
        FROM information_schema.tables
        WHERE table_schema = ?
          AND table_name IN ('users', 'categories', 'menu_items', 'dining_tables', 'orders', 'order_items')
    ");
    $databaseName = DB_NAME;
    $check->bind_param('s', $databaseName);
    $check->execute();
    $installed = (int)$check->get_result()->fetch_assoc()['table_count'] === 6;
    $check->close();

    if (!$installed && $_SERVER['REQUEST_METHOD'] === 'POST') {
        $escapedDatabaseName = str_replace('`', '``', DB_NAME);
        $db->query("CREATE DATABASE IF NOT EXISTS `" . $escapedDatabaseName . "`
                    CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci");
        $db->select_db(DB_NAME);

        $db->query("
            CREATE TABLE IF NOT EXISTS users (
                id INT AUTO_INCREMENT PRIMARY KEY,
                name VARCHAR(100) NOT NULL,
                username VARCHAR(50) NOT NULL UNIQUE,
                password_hash VARCHAR(255) NOT NULL,
                role ENUM('admin','staff') DEFAULT 'staff',
                created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
            )
        ");

        $db->query("
            CREATE TABLE IF NOT EXISTS categories (
                id INT AUTO_INCREMENT PRIMARY KEY,
                name VARCHAR(100) NOT NULL UNIQUE
            )
        ");

        $db->query("
            CREATE TABLE IF NOT EXISTS menu_items (
                id INT AUTO_INCREMENT PRIMARY KEY,
                category_id INT NULL,
                name VARCHAR(150) NOT NULL,
                description TEXT NULL,
                image_path VARCHAR(255) NULL,
                price DECIMAL(10,2) NOT NULL,
                is_available TINYINT(1) DEFAULT 1,
                FOREIGN KEY (category_id) REFERENCES categories(id)
                    ON DELETE SET NULL
            )
        ");

        $db->query("
            CREATE TABLE IF NOT EXISTS dining_tables (
                id INT AUTO_INCREMENT PRIMARY KEY,
                table_number VARCHAR(20) NOT NULL UNIQUE
            )
        ");

        $db->query("
            CREATE TABLE IF NOT EXISTS orders (
                id INT AUTO_INCREMENT PRIMARY KEY,
                order_number VARCHAR(30) NOT NULL UNIQUE,
                table_id INT NULL,
                total DECIMAL(10,2) NOT NULL DEFAULT 0,
                status ENUM('pending','preparing','ready','served','cancelled')
                    DEFAULT 'pending',
                notes TEXT NULL,
                created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
                FOREIGN KEY (table_id) REFERENCES dining_tables(id)
                    ON DELETE SET NULL
            )
        ");

        $db->query("
            CREATE TABLE IF NOT EXISTS order_items (
                id INT AUTO_INCREMENT PRIMARY KEY,
                order_id INT NOT NULL,
                menu_item_id INT NULL,
                item_name VARCHAR(150) NOT NULL,
                price DECIMAL(10,2) NOT NULL,
                quantity INT NOT NULL DEFAULT 1,
                FOREIGN KEY (order_id) REFERENCES orders(id)
                    ON DELETE CASCADE,
                FOREIGN KEY (menu_item_id) REFERENCES menu_items(id)
                    ON DELETE SET NULL
            )
        ");

        $db->query("
            CREATE TABLE IF NOT EXISTS bot_status (
                id TINYINT UNSIGNED NOT NULL PRIMARY KEY,
                last_seen DATETIME NOT NULL
            ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4
        ");

        $check = $db->prepare("SELECT id FROM users WHERE username = ?");
        $username = INSTALL_ADMIN_USERNAME;
        $check->bind_param('s', $username);
        $check->execute();

        if (!$check->get_result()->fetch_assoc()) {
            $hash = password_hash(INSTALL_ADMIN_PASSWORD, PASSWORD_DEFAULT);
            $role = 'admin';
            $name = INSTALL_ADMIN_NAME;
            $stmt = $db->prepare("
                INSERT INTO users (name, username, password_hash, role)
                VALUES (?, ?, ?, ?)
            ");
            $stmt->bind_param('ssss', $name, $username, $hash, $role);
            $stmt->execute();
            $stmt->close();
        }
        $check->close();

        foreach (['Starters', 'Main Course', 'Drinks', 'Desserts'] as $category) {
            $stmt = $db->prepare("INSERT IGNORE INTO categories (name) VALUES (?)");
            $stmt->bind_param('s', $category);
            $stmt->execute();
            $stmt->close();
        }

        for ($i = 1; $i <= 5; $i++) {
            $table = 'T' . str_pad((string)$i, 2, '0', STR_PAD_LEFT);
            $stmt = $db->prepare("INSERT IGNORE INTO dining_tables (table_number) VALUES (?)");
            $stmt->bind_param('s', $table);
            $stmt->execute();
            $stmt->close();
        }

        $installed = true;
        $success = 'Mitho Ghar installed successfully!';
    }

    $db->close();
} catch (Throwable $e) {
    $error = $e->getMessage();
}
?>
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>Mitho Ghar Installer</title>
</head>
<body>
    <h1>Mitho Ghar Installer</h1>

    <?php if ($error !== ''): ?>
        <p><?= htmlspecialchars($error, ENT_QUOTES, 'UTF-8') ?></p>
        <p>Edit <code>config/database.php</code> and reload this page.</p>
    <?php elseif ($installed): ?>
        <p><?= htmlspecialchars($success !== '' ? $success : 'Installation is already complete.', ENT_QUOTES, 'UTF-8') ?></p>
        <p>Delete <code>install.php</code> before using the application.</p>
    <?php else: ?>
        <p>Database and administrator settings are read from <code>config/database.php</code>.</p>
        <form method="post">
            <button type="submit">Install</button>
        </form>
    <?php endif; ?>
</body>
</html>
