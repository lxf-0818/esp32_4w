<?php
declare(strict_types=1);

header('Content-Type: application/json; charset=utf-8');
header('Allow: GET');
header('Cache-Control: no-store');

function respond(int $status, array $body): void
{
    http_response_code($status);
    echo json_encode($body);
    exit;
}

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'GET') {
    respond(405, ['error' => 'method_not_allowed']);
}

$afterId = $_GET['after_id'] ?? '0';
if (!is_string($afterId) || !preg_match('/\A[0-9]+\z/', $afterId)) {
    respond(400, ['error' => 'invalid_after_id']);
}

$dbHost = getenv('DB_HOST') ?: '127.0.0.1';
$dbName = getenv('DB_NAME');
$dbUser = getenv('DB_READER_USER');
$dbPassword = getenv('DB_READER_PASSWORD');

if ($dbName === false || $dbName === '' ||
    $dbUser === false || $dbUser === '' ||
    $dbPassword === false || $dbPassword === '') {
    error_log('Distance read endpoint database environment is not configured');
    respond(500, ['error' => 'server_configuration_error']);
}

try {
    $pdo = new PDO(
        "mysql:host={$dbHost};dbname={$dbName};charset=utf8mb4",
        $dbUser,
        $dbPassword,
        [
            PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION,
            PDO::ATTR_EMULATE_PREPARES => false,
        ]
    );

    $statement = $pdo->prepare(
        'SELECT id, left_cm, center_cm, right_cm, recorded_at
         FROM distance_readings
         WHERE id > :after_id
         ORDER BY id ASC
         LIMIT 1'
    );
    $statement->bindValue(':after_id', $afterId, PDO::PARAM_STR);
    $statement->execute();
    $row = $statement->fetch(PDO::FETCH_ASSOC);

    if ($row === false) {
        http_response_code(204);
        exit;
    }

    respond(200, [
        'id' => (int) $row['id'],
        'left' => (float) $row['left_cm'],
        'center' => (float) $row['center_cm'],
        'right' => (float) $row['right_cm'],
        'recorded_at' => $row['recorded_at'],
    ]);
} catch (PDOException $exception) {
    error_log('Distance read endpoint database error: ' . $exception->getMessage());
    respond(500, ['error' => 'database_error']);
}
