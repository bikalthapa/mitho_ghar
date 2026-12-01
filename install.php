<?php
declare(strict_types=1);

session_start();

define('INSTALL_DB_NAME', 'mitho_ghar');
define('CONFIG_DIR', __DIR__ . '/config');
define('CONFIG_FILE', CONFIG_DIR . '/database.php');

$error = '';
$success = '';
$installed = false;
$setupRequired = false;
$dbHostValue = 'localhost';
$dbUserValue = 'root';
$configuredDbPass = null;

if (file_exists(CONFIG_FILE)) {
    try {
        require_once CONFIG_FILE;

        if (defined('DB_HOST') && defined('DB_USER') && defined('DB_PASS')) {
            $dbHostValue = DB_HOST;
            $dbUserValue = DB_USER;
            $configuredDbPass = DB_PASS;
        }

        if (!defined('DB_NAME') || DB_NAME !== INSTALL_DB_NAME) {
            throw new RuntimeException('The saved database configuration does not match the installation database.');
        }

        mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);
        $checkDb = new mysqli(DB_HOST, DB_USER, DB_PASS, INSTALL_DB_NAME);
        $check = $checkDb->prepare("
            SELECT COUNT(*) AS table_count
            FROM information_schema.tables
            WHERE table_schema = ?
              AND table_name IN ('users', 'categories', 'menu_items', 'dining_tables', 'orders', 'order_items')
        ");
        $databaseName = INSTALL_DB_NAME;
        $check->bind_param("s", $databaseName);
        $check->execute();
        $installed = (int)$check->get_result()->fetch_assoc()['table_count'] === 6;
        $check->close();
        $checkDb->close();
        $setupRequired = !$installed;
    } catch (Throwable $e) {
        $setupRequired = true;
        $error = 'Existing database configuration could not be verified: ' . $e->getMessage();
    }
}

if ($_SERVER['REQUEST_METHOD'] === 'POST' && !$installed) {
    $error = '';
    $host = trim($_POST['db_host'] ?? $dbHostValue);
    $user = trim($_POST['db_user'] ?? $dbUserValue);
    $pass = $_POST['db_password'] ?? '';
    if ($pass === '' && $configuredDbPass !== null) {
        $pass = $configuredDbPass;
    }

    $adminName = trim($_POST['admin_name'] ?? '');
    $username = trim($_POST['admin_username'] ?? '');
    $password = $_POST['admin_password'] ?? '';

    try {
        if (!$host || !$user || !$adminName || !$username) {
            throw new Exception('Please fill all required fields.');
        }

        if (strlen($password) < 8) {
            throw new Exception('Password must contain at least 8 characters.');
        }

        mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);

        $db = new mysqli($host, $user, $pass);
        $db->set_charset('utf8mb4');

        $db->query("CREATE DATABASE IF NOT EXISTS `" . INSTALL_DB_NAME . "`
                    CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci");

        $db->select_db(INSTALL_DB_NAME);

        // Users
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

        // Categories
        $db->query("
            CREATE TABLE IF NOT EXISTS categories (
                id INT AUTO_INCREMENT PRIMARY KEY,
                name VARCHAR(100) NOT NULL UNIQUE
            )
        ");

        // Menu items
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

        // Dining tables
        $db->query("
            CREATE TABLE IF NOT EXISTS dining_tables (
                id INT AUTO_INCREMENT PRIMARY KEY,
                table_number VARCHAR(20) NOT NULL UNIQUE
            )
        ");

        // Orders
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

        // Ordered items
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

        // Create admin
        $check = $db->prepare("SELECT id FROM users WHERE username = ?");
        $check->bind_param("s", $username);
        $check->execute();

        if (!$check->get_result()->fetch_assoc()) {
            $hash = password_hash($password, PASSWORD_DEFAULT);
            $role = 'admin';

            $stmt = $db->prepare("
                INSERT INTO users (name, username, password_hash, role)
                VALUES (?, ?, ?, ?)
            ");
            $stmt->bind_param("ssss", $adminName, $username, $hash, $role);
            $stmt->execute();
            $stmt->close();
        }
        $check->close();

        // Default categories
        foreach (['Starters', 'Main Course', 'Drinks', 'Desserts'] as $category) {
            $stmt = $db->prepare("INSERT IGNORE INTO categories (name) VALUES (?)");
            $stmt->bind_param("s", $category);
            $stmt->execute();
            $stmt->close();
        }

        // Default dining tables
        for ($i = 1; $i <= 5; $i++) {
            $table = 'T' . str_pad((string)$i, 2, '0', STR_PAD_LEFT);

            $stmt = $db->prepare("
                INSERT IGNORE INTO dining_tables (table_number) VALUES (?)
            ");
            $stmt->bind_param("s", $table);
            $stmt->execute();
            $stmt->close();
        }

        // Save database configuration
        if (!is_dir(CONFIG_DIR)) {
            mkdir(CONFIG_DIR, 0755, true);
        }

        $config = "<?php\n"
            . "define('DB_HOST', " . var_export($host, true) . ");\n"
            . "define('DB_USER', " . var_export($user, true) . ");\n"
            . "define('DB_PASS', " . var_export($pass, true) . ");\n"
            . "define('DB_NAME', '" . INSTALL_DB_NAME . "');\n\n"
            . "function db(): mysqli {\n"
            . "    \$conn = new mysqli(DB_HOST, DB_USER, DB_PASS, DB_NAME);\n"
            . "    \$conn->set_charset('utf8mb4');\n"
            . "    return \$conn;\n"
            . "}\n";

        if (file_put_contents(CONFIG_FILE, $config) === false) {
            throw new Exception('Could not save database configuration.');
        }

        $db->close();

        $installed = true;
        $setupRequired = false;
        $success = 'Mitho Ghar installed successfully!';

    } catch (Throwable $e) {
        $error = $e->getMessage();
    }
}
?>

<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>Mitho Ghar Installer</title>

    <style>
        * { box-sizing: border-box; }

        body {
            margin: 0;
            min-height: 100vh;
            display: grid;
            place-items: center;
            padding: 20px;
            background: #f8f5ef;
            font-family: Arial, sans-serif;
            color: #292720;
        }

        .container {
            width: 100%;
            max-width: 480px;
            padding: 30px;
            background: white;
            border-radius: 12px;
            border: 1px solid #e8e1d7;
        }

        h1 { margin-top: 0; }
        h3 { margin-top: 25px; }

        label {
            display: block;
            margin: 12px 0 5px;
            font-weight: bold;
        }

        input {
            width: 100%;
            padding: 11px;
            border: 1px solid #ddd;
            border-radius: 6px;
        }

        button {
            width: 100%;
            margin-top: 22px;
            padding: 13px;
            border: none;
            border-radius: 6px;
            background: #b9573f;
            color: white;
            font-weight: bold;
            cursor: pointer;
        }

        .message {
            padding: 12px;
            margin: 15px 0;
            border-radius: 6px;
        }

        .success { background: #eaf5ee; color: #276749; }
        .error { background: #fff0ed; color: #a12d2d; }
    </style>
</head>

<body>

<div class="container">

    <h1>Mitho Ghar</h1>
    <p>Restaurant Management System Setup</p>

    <?php if ($error): ?>
        <div class="message error">
            <?= htmlspecialchars($error) ?>
        </div>
    <?php endif; ?>

    <?php if ($setupRequired && !$error): ?>
        <div class="message error">
            Configuration exists, but required database tables are missing. Submit the form to complete installation.
        </div>
    <?php endif; ?>

    <?php if ($success): ?>
        <div class="message success">
            <?= htmlspecialchars($success) ?>
        </div>
    <?php endif; ?>

    <?php if ($installed): ?>

        <div class="message success">
            Installation completed or configuration already exists.
        </div>

        <p>Delete <b>install.php</b> before using the application.</p>

    <?php else: ?>

        <form method="POST">

            <h3>Database Settings</h3>

            <label>MySQL Host</label>
            <input type="text" name="db_host"
                   value="<?= htmlspecialchars($dbHostValue, ENT_QUOTES, 'UTF-8') ?>" required>

            <label>MySQL Username</label>
            <input type="text" name="db_user"
                   value="<?= htmlspecialchars($dbUserValue, ENT_QUOTES, 'UTF-8') ?>" required>

            <label>MySQL Password</label>
            <input type="password" name="db_password">

            <p>Database: <b>mitho_ghar</b></p>

            <h3>Administrator Account</h3>

            <label>Full Name</label>
            <input type="text" name="admin_name" required>

            <label>Username</label>
            <input type="text" name="admin_username" required>

            <label>Password</label>
            <input type="password" name="admin_password"
                   minlength="8" required>

            <button type="submit">Install Now</button>

        </form>

    <?php endif; ?>

</div>

</body>
</html>
