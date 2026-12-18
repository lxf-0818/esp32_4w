<?php
$servername = "localhost";

// Your Database name
$dbname = "esp32_car";
// Your Database user
$username = "example_esp_board";
// Your Database user password
$password = "fullFat2021";
// Create connection
$conn = new mysqli($servername, $username, $password, $dbname);
// Check connection
if ($conn->connect_error) {
    die("Connection failed: " . $conn->connect_error);
} 

$sql = "TRUNCATE TABLE distance_readings;";
$result = $conn->query($sql);
if ($conn->query($sql) === TRUE) {
    echo "Record deleted successfully";
    $deletedRows = $mysqli->affected_rows;
    echo "Successfully deleted " . $deletedRows . " row(s).";
    $num_rows = mysqli_num_rows($result);
    echo "record deleted " . $DeletedRowsCount; 
} else {
  echo "Error deleting record: " . $conn->error;
}
$conn->close();
?> 
