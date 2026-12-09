import 'dart:async';
import 'dart:convert';
import 'dart:io';

/// Small HTTP client for the Posture Sense JSON API. Uses `dart:io` directly so
/// the app needs no networking package beyond the Flutter SDK.
class PostureApi {
  final HttpClient _client = HttpClient()..connectionTimeout = const Duration(seconds: 4);

  Future<Map<String, dynamic>> get(
    String host,
    int port,
    String path, {
    Duration timeout = const Duration(seconds: 5),
  }) {
    return _send('GET', host, port, path, timeout: timeout);
  }

  Future<Map<String, dynamic>> post(
    String host,
    int port,
    String path, {
    Duration timeout = const Duration(seconds: 30),
  }) {
    return _send('POST', host, port, path, timeout: timeout);
  }

  Future<Map<String, dynamic>> _send(
    String method,
    String host,
    int port,
    String path, {
    required Duration timeout,
  }) async {
    final uri = Uri(scheme: 'http', host: host, port: port, path: path);
    try {
      final request = await _client.openUrl(method, uri).timeout(timeout);
      request.headers.set(HttpHeaders.acceptHeader, 'application/json');
      if (method == 'POST') {
        request.headers.contentType = ContentType.json;
        request.write('{}');
      }

      final response = await request.close().timeout(timeout);
      final body = await utf8.decoder.bind(response).join().timeout(timeout);
      if (body.trim().isEmpty) {
        throw PostureApiException('Device returned an empty response (HTTP ${response.statusCode}).');
      }

      final decoded = jsonDecode(body);
      if (decoded is! Map<String, dynamic>) {
        throw const PostureApiException('Device returned an unexpected response.');
      }
      return decoded;
    } on SocketException {
      throw PostureApiException(
        'Cannot reach $host:$port. Check that the phone and device are on the same Wi-Fi.',
      );
    } on TimeoutException {
      throw PostureApiException('No response from $host:$port within ${timeout.inSeconds}s.');
    } on HandshakeException {
      throw const PostureApiException('TLS negotiation failed; the device API uses plain HTTP.');
    } on FormatException {
      throw const PostureApiException('The device returned invalid JSON.');
    }
  }

  void close() => _client.close(force: true);
}

class PostureApiException implements Exception {
  const PostureApiException(this.message);

  final String message;

  @override
  String toString() => message;
}
