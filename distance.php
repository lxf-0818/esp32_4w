<?php
declare(strict_types=1);

header('Content-Type: application/json; charset=utf-8');

function respond(int $status, array $body): void
{
    http_response_code($status);
    echo json_encode($body);
    exit;
}

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') {
    header('Allow: POST');
    respond(405, ['error' => 'method_not_allowed']);
}

$requestBody = file_get_contents('php://input');
if ($requestBody === false) {
    respond(400, ['error' => 'invalid_request_body']);
}

$input = json_decode($requestBody, true);
if (!is_array($input)) {
    respond(400, ['error' => 'invalid_json']);
}

$distances = [];
foreach (['left', 'center', 'right'] as $field) {
    if (!array_key_exists($field, $input) || !is_numeric($input[$field])) {
        respond(400, ['error' => 'invalid_distance', 'field' => $field]);
    }

    $distance = (float) $input[$field];
    if (!is_finite($distance) || $distance < 0 || $distance > 300) {
        respond(400, ['error' => 'distance_out_of_range', 'field' => $field]);
    }
    $distances[$field] = $distance;
}

 $dbHost = getenv('DB_HOST') ?: '127.0.0.1';
 $dbName = getenv('DB_NAME');
 $dbUser = getenv('DB_USER');
 $dbPassword = getenv('DB_PASSWORD');

// if ($dbName === false || $dbName === '' ||
//     $dbUser === false || $dbUser === '' ||
//     $dbPassword === false || $dbPassword === '') {
//     error_log('Distance endpoint database environment is not configured');
//     respond(500, ['error' => 'server_configuration_error']);
// }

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
        'INSERT INTO distance_readings (left_cm, center_cm, right_cm)
         VALUES (:left_cm, :center_cm, :right_cm)'
    );
    $statement->execute([
        ':left_cm' => $distances['left'],
        ':center_cm' => $distances['center'],
        ':right_cm' => $distances['right'],
    ]);

    respond(201, ['status' => 'saved', 'id' => (int) $pdo->lastInsertId()]);
} catch (PDOException $exception) {
    error_log('Distance endpoint database error: ' . $exception->getMessage());
    respond(500, ['error' => 'database_error']);
}
