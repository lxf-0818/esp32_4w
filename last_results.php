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
$dbHost = "localhost";
$dbName ="esp32_car";
$dbUser = "example_esp_board";
$dbPassword = "fullFat2021";

// $dbHost = getenv('DB_HOST') ?: '127.0.0.1';
// $dbName = getenv('DB_NAME');
// $dbUser = getenv('DB_READER_USER');
// $dbPassword = getenv('DB_READER_PASSWORD');

if ($dbName === false || $dbName === '' ||
    $dbUser === false || $dbUser === '' ||
    $dbPassword === false || $dbPassword === '') {
    error_log('Last results endpoint database environment is not configured');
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

    $statement = $pdo->query(
        'SELECT id,
                LEAST(left_cm, center_cm, right_cm) AS distance,
                CASE
                    WHEN left_cm <= center_cm AND left_cm <= right_cm THEN \'left\'
                    WHEN center_cm <= right_cm THEN \'center\'
                    ELSE \'right\'
                END AS direction,
                recorded_at
         FROM distance_readings
         WHERE LEAST(left_cm, center_cm, right_cm) >= 1
         ORDER BY id DESC
         LIMIT 1'
    );
    $row = $statement->fetch(PDO::FETCH_ASSOC);

    if ($row === false) {
        $latestStatement = $pdo->query(
            'SELECT id,
                    LEAST(left_cm, center_cm, right_cm) AS distance,
                    CASE
                        WHEN left_cm <= center_cm AND left_cm <= right_cm THEN \'left\'
                        WHEN center_cm <= right_cm THEN \'center\'
                        ELSE \'right\'
                    END AS direction,
                    recorded_at
             FROM distance_readings
             ORDER BY id DESC
             LIMIT 1'
        );
        $row = $latestStatement->fetch(PDO::FETCH_ASSOC);

        if ($row === false) {
            http_response_code(204);
            exit;
        }
    }

    respond(200, [
        'id' => (int) $row['id'],
        'distance' => (float) $row['distance'],
        'direction' => $row['direction'],
        'recorded_at' => $row['recorded_at'],
    ]);
} catch (PDOException $exception) {
    error_log('Last results endpoint database error: ' . $exception->getMessage());
    respond(500, ['error' => 'database_error']);
}
