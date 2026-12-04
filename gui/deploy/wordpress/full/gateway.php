<?php
declare(strict_types=1);

const BASE_PATH = '/stock-analytics';
const BACKEND = 'http://stock-analytics-full:8080';
const BACKEND_HOST = '127.0.0.1:8080';
const REQUEST_LIMIT = 8192;
const RESPONSE_LIMIT = 2097152;

header('Content-Type: application/json; charset=utf-8');
header('Cache-Control: private, no-store');
header('X-Content-Type-Options: nosniff');

function rejectRequest(int $status, string $code, string $message): never
{
    http_response_code($status);
    echo json_encode([
        'success' => false,
        'data' => null,
        'error' => ['code' => $code, 'message' => $message],
        'metrics' => null,
    ], JSON_UNESCAPED_UNICODE);
    exit;
}

// Apache authenticates the entire application directory before rewriting API requests here.
if (($_SERVER['REMOTE_USER'] ?? '') === '') {
    rejectRequest(403, 'AUTHENTICATION_REQUIRED', '请先登录实操工作台');
}

[$uri, $query] = array_pad(explode('?', $_SERVER['REQUEST_URI'] ?? '', 2), 2, '');
$path = substr($uri, strlen(BASE_PATH));
if (!str_starts_with($uri, BASE_PATH . '/api/') || strlen($path) > 1024 ||
    preg_match('~\A/api(?:/[A-Za-z0-9_-]+)+\z~', $path) !== 1) {
    rejectRequest(404, 'NOT_FOUND', 'API 路径不存在');
}
if (strlen($query) > 4096 || preg_match('/[\x00-\x20\x7f#]/', $query) === 1) {
    rejectRequest(400, 'INVALID_QUERY', '查询参数无效或过长');
}

$method = $_SERVER['REQUEST_METHOD'] ?? '';
if (!in_array($method, ['GET', 'POST', 'PATCH', 'DELETE'], true)) {
    header('Allow: GET, POST, PATCH, DELETE');
    rejectRequest(405, 'METHOD_NOT_ALLOWED', '此接口不支持该 HTTP 方法');
}

$headers = ['Host: ' . BACKEND_HOST, 'Accept: application/json'];
$body = null;
if ($method !== 'GET') {
    $publicOrigin = getenv('STOCK_ANALYTICS_PUBLIC_ORIGIN');
    if (!$publicOrigin || ($_SERVER['HTTP_ORIGIN'] ?? '') !== $publicOrigin ||
        ($_SERVER['HTTP_SEC_FETCH_SITE'] ?? '') === 'cross-site') {
        rejectRequest(403, 'INVALID_ORIGIN', '写操作仅接受同源请求');
    }
    $body = file_get_contents('php://input', false, null, 0, REQUEST_LIMIT + 1);
    if ($body === false || strlen($body) > REQUEST_LIMIT) {
        rejectRequest(413, 'REQUEST_TOO_LARGE', '请求超过大小限制');
    }
    if ($body !== '') {
        $contentType = strtolower(trim(explode(';', $_SERVER['CONTENT_TYPE'] ?? '', 2)[0]));
        if ($contentType !== 'application/json') {
            rejectRequest(415, 'INVALID_CONTENT_TYPE', '请提交 JSON 请求');
        }
        $headers[] = 'Content-Type: application/json';
    }
    $headers[] = 'Origin: http://' . BACKEND_HOST;
}

$response = '';
$curl = curl_init(BACKEND . $path . ($query === '' ? '' : '?' . $query));
$options = [
    CURLOPT_CUSTOMREQUEST => $method,
    CURLOPT_HTTPHEADER => $headers,
    CURLOPT_PROXY => '',
    CURLOPT_FOLLOWLOCATION => false,
    CURLOPT_CONNECTTIMEOUT_MS => 1000,
    CURLOPT_TIMEOUT_MS => $path === '/api/qa' ? 95000 : 12000,
    CURLOPT_WRITEFUNCTION => static function (CurlHandle $handle, string $chunk) use (&$response): int {
        if (strlen($response) + strlen($chunk) > RESPONSE_LIMIT) {
            return 0;
        }
        $response .= $chunk;
        return strlen($chunk);
    },
];
if ($body !== null) {
    $options[CURLOPT_POSTFIELDS] = $body;
}
$ok = curl_setopt_array($curl, $options) && curl_exec($curl);
$status = curl_getinfo($curl, CURLINFO_RESPONSE_CODE);
if (!$ok || $status < 200 || ($status >= 300 && $status < 400) || $status >= 600) {
    rejectRequest(502, 'BACKEND_UNAVAILABLE', '实操服务暂时不可用');
}

http_response_code($status);
echo $response;
