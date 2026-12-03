<?php
/**
 * Accept one PocketBot .rt3 and keep it when it is richer than the stored file.
 *
 * POST the route to this script. The map name is the X-PocketBot-Map header.
 * DreamHost's firewall rejects any request whose body contains a zero byte,
 * and a route file is binary, so the launcher sends base64 and sets
 * X-PocketBot-Encoding: base64. A raw body is still accepted when it arrives.
 * The file is written as routes/{map}.rt3. A claimed coverage number does
 * not beat a route with more nodes.
 */
declare(strict_types=1);

const ROUTE_MAX_BYTES = 2097152;
const ROUTE_TRAIL = 750;
/** A queued library can be a few dozen maps, so allow more than one batch. */
const ROUTE_HOUR_LIMIT = 60;

require_once __DIR__ . '/route_log.php';

header('Content-Type: application/json; charset=utf-8');

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') {
    http_response_code(405);
    echo json_encode(['ok' => false, 'error' => 'POST a route file.']);
    exit;
}

function route_fail(int $status, string $error): void {
    http_response_code($status);
    echo json_encode(['ok' => false, 'error' => $error]);
    exit;
}

function route_map_name(string $raw): string {
    $name = strtolower(trim($raw));
    if ($name === '' || strlen($name) > 80 || !preg_match('/^[a-z0-9_.-]{1,80}$/', $name)) {
        route_fail(400, 'The map name is not usable.');
    }
    if ($name[0] === '.') {
        route_fail(400, 'The map name is not usable.');
    }
    return $name;
}

function route_rate_ok(): bool {
    $dir = __DIR__ . '/route-limit';
    if (!is_dir($dir) && !mkdir($dir, 0755, true) && !is_dir($dir)) {
        return true;
    }
    $ip = $_SERVER['REMOTE_ADDR'] ?? 'unknown';
    $key = preg_replace('/[^0-9a-fA-F:.]/', '', $ip) ?: 'unknown';
    $path = $dir . '/' . $key;
    $now = time();
    $hits = [];
    if (is_file($path)) {
        $decoded = json_decode((string) file_get_contents($path), true);
        if (is_array($decoded)) {
            foreach ($decoded as $stamp) {
                if (is_int($stamp) && $stamp > $now - 3600) {
                    $hits[] = $stamp;
                }
            }
        }
    }
    if (count($hits) >= ROUTE_HOUR_LIMIT) {
        return false;
    }
    $hits[] = $now;
    file_put_contents($path, json_encode($hits), LOCK_EX);
    return true;
}

final class RouteReader {
    private string $data;
    private int $off = 0;
    private int $len;

    public function __construct(string $data) {
        $this->data = $data;
        $this->len = strlen($data);
    }

    public function remaining(): int {
        return $this->len - $this->off;
    }

    private function need(int $n): string {
        if ($n < 0 || $this->off + $n > $this->len) {
            throw new RuntimeException('short');
        }
        $chunk = substr($this->data, $this->off, $n);
        $this->off += $n;
        return $chunk;
    }

    public function i32(): int {
        $u = unpack('V', $this->need(4));
        $v = $u[1];
        if ($v >= 0x80000000) {
            $v -= 0x100000000;
        }
        return $v;
    }

    public function f32(): float {
        $u = unpack('f', $this->need(4));
        return (float) $u[1];
    }

    public function vec(): void {
        $u = unpack('f3', $this->need(12));
        if ($u === false || count($u) !== 3) {
            throw new RuntimeException('coord');
        }
        foreach ($u as $value) {
            if (!is_finite((float) $value)) {
                throw new RuntimeException('coord');
            }
        }
    }

    public function i16(): int {
        $u = unpack('v', $this->need(2));
        $v = $u[1];
        if ($v >= 0x8000) {
            $v -= 0x10000;
        }
        return $v;
    }

    public function i8(): int {
        $v = ord($this->need(1));
        if ($v >= 0x80) {
            $v -= 0x100;
        }
        return $v;
    }
}

function route_float_run(RouteReader $r): void {
    $n = 0;
    $value = $r->f32();
    while ($value >= 0) {
        $n++;
        if ($n > 500) {
            throw new RuntimeException('run');
        }
        $value = $r->f32();
    }
}

/** @return array{version:int,nodes:int,coverage:int} */
function route_parse(string $data): array {
    if ($data === '' || strlen($data) > ROUTE_MAX_BYTES) {
        throw new RuntimeException('size');
    }
    $r = new RouteReader($data);
    $version = $r->i32();
    if ($version < 10 || $version > 14) {
        throw new RuntimeException('version');
    }
    $coverage = 0;
    if ($version >= 14) {
        $ideal = $r->i32();
        $low = $r->i32();
        $high = $r->i32();
        $bots = $r->i32();
        $trip = $r->f32();
        $degree = $r->f32();
        $items = $r->i32();
        $spawns = $r->i32();
        $coverage = $r->i32();
        unset($ideal, $low, $high);
        if ($coverage < 0 || $coverage > 100) {
            throw new RuntimeException('coverage');
        }
        if ($items < 0 || $items > 10000 || $spawns < 0 || $spawns > 512) {
            throw new RuntimeException('counts');
        }
        if ($bots < 0 || $bots > 64) {
            throw new RuntimeException('bots');
        }
        if (!is_finite($trip) || !is_finite($degree)) {
            throw new RuntimeException('score');
        }
    }
    if ($version > 6) {
        $marker = $r->i32();
        $paths = 0;
        while ($marker > -1) {
            $paths++;
            if ($paths > 64) {
                throw new RuntimeException('flagpaths');
            }
            $r->vec(); $r->vec(); $r->vec();
            $marker = $r->i32();
        }
    }
    if ($version >= 4) {
        route_float_run($r);
        route_float_run($r);
    }
    if ($version > 12) {
        route_float_run($r);
    }
    if ($version > 10) {
        $teams = 0;
        while (true) {
            $team = $r->i32();
            if ($team <= -1) {
                break;
            }
            $teams++;
            if ($teams > 8) {
                throw new RuntimeException('flags');
            }
            $r->vec(); $r->vec();
        }
    }
    if ($version > 11) {
        $flag = $r->i32();
        $items = 0;
        while ($flag > -1) {
            $items++;
            if ($items > 80) {
                throw new RuntimeException('ctf');
            }
            $length = 0;
            while (true) {
                $byte = $r->i8();
                if ($byte === 0) {
                    break;
                }
                $length++;
                if ($length > 80) {
                    throw new RuntimeException('name');
                }
            }
            $r->vec(); $r->vec();
            $flag = $r->i32();
        }
    }
    $nodes = 0;
    while ($r->remaining() > 0) {
        if ($r->remaining() < 4) {
            throw new RuntimeException('trailing');
        }
        $node = $r->i32();
        if ($node < 0 || $node >= ROUTE_TRAIL) {
            throw new RuntimeException('node');
        }
        $r->i32();
        $r->vec(); $r->f32(); $r->vec(); $r->vec(); $r->vec(); $r->vec();
        if ($version > 1) {
            $r->i32();
            $r->i8();
        }
        $steps = 0;
        while (true) {
            $step = $r->i16();
            $steps++;
            if ($steps > 80) {
                throw new RuntimeException('paths');
            }
            if ($step === -2) {
                break;
            }
        }
        $steps = 0;
        while (true) {
            $link = $version >= 10 ? $r->i8() : $r->i16();
            $steps++;
            if ($steps > 800) {
                throw new RuntimeException('links');
            }
            if ($link === -99) {
                break;
            }
            if ($version < 10) {
                $r->i8();
            }
        }
        $nodes++;
        if ($nodes > ROUTE_TRAIL) {
            throw new RuntimeException('too many');
        }
    }
    if ($nodes < 1 || $r->remaining() !== 0) {
        throw new RuntimeException('empty');
    }
    return ['version' => $version, 'nodes' => $nodes, 'coverage' => $coverage];
}

/** @param array{version:int,nodes:int,coverage:int} $info */
function route_rank(array $info): array {
    return [$info['nodes'], $info['coverage'], $info['version']];
}

$map = route_map_name((string) ($_SERVER['HTTP_X_POCKETBOT_MAP'] ?? ''));

$body = file_get_contents('php://input');
if ($body === false || $body === '') {
    route_fail(400, 'The upload was empty.');
}
$encoding = strtolower(trim((string) ($_SERVER['HTTP_X_POCKETBOT_ENCODING'] ?? '')));
if ($encoding === 'base64') {
    // 2 MiB of route bytes is 2796204 characters of base64, plus a little padding.
    $text = preg_replace('/\s+/', '', $body);
    if (!is_string($text) || $text === '' || strlen($text) > 2796216) {
        route_fail(400, 'The upload could not be read.');
    }
    $decoded = base64_decode($text, true);
    if ($decoded === false || $decoded === '') {
        route_fail(400, 'The upload could not be read.');
    }
    $body = $decoded;
}
try {
    $incoming = route_parse($body);
} catch (RuntimeException $exc) {
    route_fail(400, 'That file is not a route.');
}
if (!route_rate_ok()) {
    route_fail(429, 'Too many routes from this address. Try again later.');
}

$dir = __DIR__ . '/routes';
if (!is_dir($dir) && !mkdir($dir, 0755, true) && !is_dir($dir)) {
    route_fail(500, 'The route folder is not writable.');
}
$dest = $dir . '/' . $map . '.rt3';
$kept = 'uploaded';
if (is_file($dest)) {
    $existingRaw = file_get_contents($dest);
    if ($existingRaw !== false) {
        try {
            $existing = route_parse($existingRaw);
            if (route_rank($existing) >= route_rank($incoming)) {
                route_log([
                    'action' => 'upload',
                    'map' => $map,
                    'bytes' => strlen($body),
                    'kept' => 'existing',
                    'nodes' => $incoming['nodes'],
                    'version' => $incoming['version'],
                    'coverage' => $incoming['coverage'],
                    'stored_nodes' => $existing['nodes'],
                ]);
                echo json_encode([
                    'ok' => true,
                    'kept' => 'existing',
                    'nodes' => $existing['nodes'],
                ]);
                exit;
            }
        } catch (RuntimeException $exc) {
            // A stored file that no longer parses is replaced.
        }
    }
}

$tmp = $dest . '.part';
if (file_put_contents($tmp, $body, LOCK_EX) === false) {
    route_fail(500, 'The route could not be saved.');
}
if (!rename($tmp, $dest)) {
    @unlink($tmp);
    route_fail(500, 'The route could not be saved.');
}
route_log([
    'action' => 'upload',
    'map' => $map,
    'bytes' => strlen($body),
    'kept' => 'uploaded',
    'nodes' => $incoming['nodes'],
    'version' => $incoming['version'],
    'coverage' => $incoming['coverage'],
]);
echo json_encode([
    'ok' => true,
    'kept' => $kept,
    'nodes' => $incoming['nodes'],
]);
