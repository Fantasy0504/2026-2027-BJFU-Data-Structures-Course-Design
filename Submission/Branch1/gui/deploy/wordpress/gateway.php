<?php
declare(strict_types=1);

const REQUEST_LIMIT = 8192;
const RESPONSE_LIMIT = 1048576;
const BACKEND = 'http://stock-analytics-demo:8080';
const BACKEND_HOST = '127.0.0.1:8080';

header('Content-Type: application/json; charset=utf-8');
header('Cache-Control: no-store');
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

[$uri, $query] = array_pad(explode('?', $_SERVER['REQUEST_URI'] ?? '', 2), 2, '');
if (!str_starts_with($uri, '/stock-analytics/api/')) {
    rejectRequest(404, 'NOT_FOUND', 'API 路径不存在');
}
$path = substr($uri, strlen('/stock-analytics'));
$readOnly = in_array($path, [
    '/api/health',
    '/api/system/info',
    '/api/system/modules',
    '/api/stocks',
    '/api/search',
    '/api/trading',
    '/api/trading/options',
    '/api/parallel',
    '/api/graph/entities',
    '/api/graph/neighbors',
    '/api/graph/recommendations',
], true) || preg_match('~\A/api/stocks/(?:position/[0-9]{1,10}|[A-Za-z0-9_-]{1,64}(?:/history)?)\z~', $path) === 1;
$graphText = in_array($path, ['/api/graph/recognize', '/api/graph/extract'], true);
if (!$readOnly && !$graphText) {
    rejectRequest(404, 'NOT_FOUND', '公开演示未开放此接口');
}

$method = $readOnly ? 'GET' : 'POST';
if (($_SERVER['REQUEST_METHOD'] ?? '') !== $method) {
    header('Allow: ' . $method);
    rejectRequest(405, 'METHOD_NOT_ALLOWED', '公开演示未开放此操作');
}
if (strlen($query) > 4096 || preg_match('/[\x00-\x20\x7f#]/', $query) === 1) {
    rejectRequest(400, 'INVALID_QUERY', '查询参数无效或过长');
}

$headers = ['Host: ' . BACKEND_HOST, 'Accept: application/json'];
$body = null;
if ($graphText) {
    $publicOrigin = getenv('STOCK_ANALYTICS_PUBLIC_ORIGIN');
    if (!$publicOrigin || ($_SERVER['HTTP_ORIGIN'] ?? '') !== $publicOrigin ||
        ($_SERVER['HTTP_SEC_FETCH_SITE'] ?? '') === 'cross-site') {
        rejectRequest(403, 'INVALID_ORIGIN', '图谱分析仅接受同源请求');
    }
    $contentType = strtolower(trim(explode(';', $_SERVER['CONTENT_TYPE'] ?? '', 2)[0]));
    if ($contentType !== 'application/json') {
        rejectRequest(415, 'INVALID_CONTENT_TYPE', '请提交 JSON 请求');
    }
    $body = file_get_contents('php://input', false, null, 0, REQUEST_LIMIT + 1);
    if ($body === false || strlen($body) > REQUEST_LIMIT) {
        rejectRequest(413, 'REQUEST_TOO_LARGE', '请求超过大小限制');
    }
    $headers[] = 'Content-Type: application/json';
    $headers[] = 'Origin: http://' . BACKEND_HOST;
}

$response = '';
$curl = curl_init(BACKEND . $path . ($query === '' ? '' : '?' . $query));
$options = [
    CURLOPT_HTTPHEADER => $headers,
    CURLOPT_PROXY => '',
    CURLOPT_FOLLOWLOCATION => false,
    CURLOPT_CONNECTTIMEOUT_MS => 1000,
    CURLOPT_TIMEOUT_MS => 12000,
    CURLOPT_WRITEFUNCTION => static function (CurlHandle $handle, string $chunk) use (&$response): int {
        $length = strlen($chunk);
        if (strlen($response) + $length > RESPONSE_LIMIT) {
            return 0;
        }
        $response .= $chunk;
        return $length;
    },
];
if ($body !== null) {
    $options[CURLOPT_POST] = true;
    $options[CURLOPT_POSTFIELDS] = $body;
}
$ok = curl_setopt_array($curl, $options) && curl_exec($curl);
$status = curl_getinfo($curl, CURLINFO_RESPONSE_CODE);
if (!$ok || $status < 200 || ($status >= 300 && $status < 400) || $status >= 600) {
    rejectRequest(502, 'DEMO_UNAVAILABLE', '演示服务暂时不可用');
}

if ($path === '/api/system/info' && $status === 200) {
    $info = json_decode($response, true);
    if (!is_array($info['data']['dataFiles'] ?? null)) {
        rejectRequest(502, 'DEMO_UNAVAILABLE', '无法读取演示系统状态');
    }
    foreach ($info['data']['dataFiles'] as $index => $file) {
        $info['data']['dataFiles'][$index]['path'] = basename($file['path']);
        $info['data']['dataFiles'][$index]['label'] = preg_replace('/\A课程/u', '合成', $file['label']);
    }
    unset($info['data']['environment']['platformRelease']);
    $response = json_encode($info, JSON_UNESCAPED_UNICODE);
}

http_response_code($status);
echo $response;
