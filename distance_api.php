<?php
declare(strict_types=1);

//   /etc/php/7.4/fpm/pool.d/www.conf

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

// $expectedApiKey = getenv('API_KEY');
$expectedApiKey = "foo";
if ($expectedApiKey === false || $expectedApiKey === '') {
    error_log('Distance endpoint API key is not configured');
    respond(500, ['error' => 'server_configuration_error']);
}

$requestBody = file_get_contents('php://input');
if ($requestBody === false) {
    respond(400, ['error' => 'invalid_request_body']);
}

$input = json_decode($requestBody, true);
if (!is_array($input)) {
    respond(400, ['error' => 'invalid_json']);
}

if (!isset($input['apikey']) || !is_string($input['apikey']) ||
    !hash_equals($expectedApiKey, $input['apikey'])) {
    respond(401, ['error' => 'unauthorized']);
}

$distances = [];
foreach (['left', 'center', 'right'] as $field) {
    if (!array_key_exists($field, $input)) {
        respond(400, ['error' => 'invalid_distance', 'field' => $field]);
    }

    $value = $input[$field];
    $isHexInteger = is_string($value) &&
        preg_match('/\A0[xX][0-9a-fA-F]+\z/', $value) === 1;
    if (!$isHexInteger && !is_numeric($value)) {
        respond(400, ['error' => 'invalid_distance', 'field' => $field]);
    }

    $distance = $isHexInteger
        ? (float) hexdec(substr($value, 2))
        : (float) $value;
    // if (!is_finite($distance) || $distance < 0 || $distance >= 300) {
    //     respond(400, ['error' => 'distance_out_of_range', 'field' => $field]);
    // }
    $distances[$field] = $distance;
}

if (in_array(300.0, $distances, true)) {
    http_response_code(204);
    exit;
}

$extra = $input['extra'] ?? '';
if (!is_string($extra)) {
    respond(400, ['error' => 'invalid_extra']);
}
if (strlen($extra) > 255) {
    respond(400, ['error' => 'extra_too_long']);
}

$stats = filter_var($input['stats'] ?? 0, FILTER_VALIDATE_INT);
if ($stats === false || $stats < 0) {
    respond(400, ['error' => 'invalid_stats']);
}
$dbHost = "localhost";
$dbName ="esp32_car";
$dbUser = "example_esp_board";
$dbPassword = "fullFat2021";

//$dbHost = getenv('DB_HOST') ?: '127.0.0.1';
//$dbName = getenv('DB_NAME');
//$dbUser = getenv('DB_USER');
//$dbPassword = getenv('DB_PASSWORD');

if ($dbName === false || $dbName === '' ||
    $dbUser === false || $dbUser === '' ||
    $dbPassword === false || $dbPassword === '') {
    error_log('Distance endpoint database environment is not configured');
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
        'INSERT INTO distance_readings (left_cm, center_cm, right_cm, extra, stats)
         VALUES (:left_cm, :center_cm, :right_cm, :extra, :stats)'
    );
    $statement->execute([
        ':left_cm' => $distances['left'],
        ':center_cm' => $distances['center'],
        ':right_cm' => $distances['right'],
        ':extra' => $extra,
        ':stats' => $stats,
    ]);

    respond(201, ['status' => 'saved', 'id' => (int) $pdo->lastInsertId()]);
} catch (PDOException $exception) {
    error_log('Distance endpoint database error: ' . $exception->getMessage());
    respond(500, ['error' => 'database_error']);
}
