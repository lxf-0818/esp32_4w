<?php
header('Content-Type: application/json; charset=utf-8');

$servername = "localhost";

// Your Database name
$dbname = "esp32_car";
// Your Database user
$username = "example_esp_board";
// Your Database user password
$password = "fullFat2021";

mysqli_report(MYSQLI_REPORT_ERROR | MYSQLI_REPORT_STRICT);

try {
    $conn = new mysqli($servername, $username, $password, $dbname);
    $countResult = $conn->query("SELECT COUNT(*) AS row_count FROM distance_readings");
    $row = $countResult->fetch_assoc();
    $deletedRows = (int) $row['row_count'];

    $conn->query("TRUNCATE TABLE distance_readings");
    echo json_encode([
        "success" => true,
        "deleted_rows" => $deletedRows
    ]);
} catch (mysqli_sql_exception $exception) {
    error_log("truncate.php database operation failed: " . $exception->getMessage());
    http_response_code(500);
    echo json_encode([
        "success" => false,
        "error" => "Database operation failed"
    ]);
} finally {
    if (isset($conn)) {
        $conn->close();
    }
}
?>
