<?php
/**
 * Send a shared route, the snapshot zip, or the manifest, and log the download.
 *
 * The public URLs stay /routes/{map}.rt3, /routes.zip, and /routes.json.
 * .htaccess rewrites those onto this script so a static file hit is recorded.
 */
declare(strict_types=1);

require_once __DIR__ . '/route_log.php';

function serve_missing(): void {
    http_response_code(404);
    exit;
}

$map = strtolower(trim((string) ($_GET['map'] ?? '')));
$file = (string) ($_GET['file'] ?? '');
$path = '';
$event = ['action' => 'download'];

if ($map !== '') {
    if (!preg_match('/^[a-z0-9_.-]{1,80}$/', $map) || $map[0] === '.') {
        serve_missing();
    }
    $path = __DIR__ . '/routes/' . $map . '.rt3';
    $event['map'] = $map;
} elseif ($file === 'routes.zip' || $file === 'routes.json') {
    $path = __DIR__ . '/' . $file;
    $event['file'] = $file;
} else {
    serve_missing();
}

if (!is_file($path)) {
    serve_missing();
}
$size = filesize($path);
if ($size === false) {
    serve_missing();
}
$event['bytes'] = $size;
route_log($event);

$ext = strtolower(pathinfo($path, PATHINFO_EXTENSION));
$types = [
    'rt3' => 'application/octet-stream',
    'zip' => 'application/zip',
    'json' => 'application/json; charset=utf-8',
];
header('Content-Type: ' . ($types[$ext] ?? 'application/octet-stream'));
header('Content-Length: ' . (string) $size);
header('X-Content-Type-Options: nosniff');
readfile($path);
