<?php
/**
 * Append one JSON line per route transfer.
 *
 * route-data/events.jsonl is the raw log for a later dashboard.
 * Each line has t (UTC), ip, action (upload or download), and the map or file.
 */
declare(strict_types=1);

function route_log(array $event): void {
    try {
        $dir = __DIR__ . '/route-data';
        if (!is_dir($dir) && !@mkdir($dir, 0755, true) && !is_dir($dir)) {
            return;
        }
        $record = array_merge([
            't' => gmdate('c'),
            'ip' => (string) ($_SERVER['REMOTE_ADDR'] ?? ''),
        ], $event);
        $line = json_encode($record, JSON_UNESCAPED_SLASHES);
        if ($line === false) {
            return;
        }
        $handle = @fopen($dir . '/events.jsonl', 'ab');
        if ($handle === false) {
            return;
        }
        if (flock($handle, LOCK_EX)) {
            fwrite($handle, $line . "\n");
            fflush($handle);
            flock($handle, LOCK_UN);
        }
        fclose($handle);
    } catch (Throwable $exc) {
        return;
    }
}
