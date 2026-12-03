<?php
/**
 * Rebuild routes.zip and routes.json from the routes folder.
 *
 * Dreamhost cron, once an hour:
 * php /home/USER/subcog.net/pocketbot/rebuild-routes.php
 *
 * A browser request does nothing. Uploads land as individual .rt3 files
 * immediately; this zip is only the bulk snapshot.
 */
if (PHP_SAPI !== 'cli') {
    http_response_code(404);
    exit;
}

$dir = __DIR__ . '/routes';
if (!is_dir($dir)) {
    fwrite(STDERR, "No routes directory\n");
    exit(1);
}

$maps = [];
foreach (scandir($dir) as $leaf) {
    if (strlen($leaf) < 5 || substr(strtolower($leaf), -4) !== '.rt3') {
        continue;
    }
    $name = substr($leaf, 0, -4);
    if (!preg_match('/^[a-z0-9_.-]{1,80}$/', $name)) {
        continue;
    }
    $path = $dir . '/' . $leaf;
    $size = filesize($path);
    if ($size === false || $size < 1) {
        continue;
    }
    $maps[$name] = [
        'bytes' => $size,
        'mtime' => filemtime($path) ?: 0,
    ];
}
ksort($maps);

$jsonPath = __DIR__ . '/routes.json';
$jsonTmp = $jsonPath . '.tmp';
$encoded = json_encode([
    'generated' => gmdate('c'),
    'maps' => $maps,
], JSON_UNESCAPED_SLASHES);
if ($encoded === false || file_put_contents($jsonTmp, $encoded) === false) {
    fwrite(STDERR, "Could not write routes.json\n");
    exit(1);
}
rename($jsonTmp, $jsonPath);

$zipPath = __DIR__ . '/routes.zip';
$zipTmp = $zipPath . '.tmp';
if (is_file($zipTmp)) {
    unlink($zipTmp);
}
$zip = new ZipArchive();
if ($zip->open($zipTmp, ZipArchive::CREATE) !== true) {
    fwrite(STDERR, "Could not open routes zip\n");
    exit(1);
}
foreach ($maps as $name => $_meta) {
    $zip->addFile($dir . '/' . $name . '.rt3', $name . '.rt3');
}
$zip->close();
rename($zipTmp, $zipPath);
fwrite(STDOUT, count($maps) . " routes\n");
