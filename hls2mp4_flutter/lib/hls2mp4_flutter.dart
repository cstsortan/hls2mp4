import 'dart:async';
import 'dart:ffi' as ffi;
import 'dart:io';
import 'dart:isolate';

import 'package:ffi/ffi.dart';

import 'hls2mp4_flutter_bindings_generated.dart';

class ConvertResult {
  final bool success;
  final String? errorMessage;
  final int errorCode;

  ConvertResult({
    required this.success,
    this.errorMessage,
    this.errorCode = 0,
  });
}

class ConvertProgress {
  final int segmentsDone;
  final int segmentsTotal;

  double get fraction =>
      segmentsTotal > 0 ? segmentsDone / segmentsTotal : 0.0;

  ConvertProgress(this.segmentsDone, this.segmentsTotal);
}

const String _libName = 'hls2mp4_flutter';

ffi.DynamicLibrary _openLibrary() {
  if (Platform.isIOS) {
    // iOS uses static linking — symbols are in the process.
    return ffi.DynamicLibrary.process();
  }
  if (Platform.isMacOS) {
    return ffi.DynamicLibrary.open('$_libName.framework/$_libName');
  }
  if (Platform.isAndroid || Platform.isLinux) {
    return ffi.DynamicLibrary.open('lib$_libName.so');
  }
  if (Platform.isWindows) {
    return ffi.DynamicLibrary.open('$_libName.dll');
  }
  throw UnsupportedError('Unknown platform: ${Platform.operatingSystem}');
}

class Hls2Mp4Converter {
  /// Convert an HLS URL to an MP4 file.
  ///
  /// Runs on a separate isolate so it never blocks the UI thread.
  /// [onProgress] is called with progress updates as segments are downloaded.
  static Future<ConvertResult> convert({
    required String inputUrl,
    required String outputPath,
    void Function(ConvertProgress)? onProgress,
    int timeoutMs = 0,
    int maxRetries = 0,
  }) async {
    final progressPort = ReceivePort();
    final resultCompleter = Completer<ConvertResult>();

    progressPort.listen((message) {
      if (message is List && message.length == 2) {
        // Progress: [done, total]
        onProgress?.call(ConvertProgress(message[0] as int, message[1] as int));
      } else if (message is Map) {
        // Result
        resultCompleter.complete(ConvertResult(
          success: message['success'] as bool,
          errorMessage: message['errorMessage'] as String?,
          errorCode: message['errorCode'] as int? ?? 0,
        ));
        progressPort.close();
      }
    });

    await Isolate.spawn(
      _isolateEntry,
      _ConvertRequest(
        inputUrl: inputUrl,
        outputPath: outputPath,
        sendPort: progressPort.sendPort,
        timeoutMs: timeoutMs,
        maxRetries: maxRetries,
      ),
    );

    return resultCompleter.future;
  }

  static void _isolateEntry(_ConvertRequest request) {
    final lib = _openLibrary();
    final bindings = Hls2mp4Bindings(lib);

    final inputUrlNative = request.inputUrl.toNativeUtf8();
    final outputPathNative = request.outputPath.toNativeUtf8();

    final opts = calloc<hls2mp4_options>();
    opts.ref.input_url = inputUrlNative.cast();
    opts.ref.output_path = outputPathNative.cast();
    opts.ref.timeout_ms = request.timeoutMs;
    opts.ref.max_retries = request.maxRetries;

    // Progress callback: runs synchronously on the C thread.
    // SendPort.send() is thread-safe, delivers to main isolate immediately.
    final progressCallback = ffi.NativeCallable<
        ffi.Void Function(
          ffi.Int,
          ffi.Int,
          ffi.Pointer<ffi.Void>,
        )>.isolateLocal(
      (int done, int total, ffi.Pointer<ffi.Void> userdata) {
        request.sendPort.send([done, total]);
      },
    );
    opts.ref.on_progress = progressCallback.nativeFunction;
    opts.ref.on_log = ffi.nullptr;
    opts.ref.userdata = ffi.nullptr;

    final result = bindings.hls2mp4_convert(opts);

    progressCallback.close();
    calloc.free(inputUrlNative);
    calloc.free(outputPathNative);
    calloc.free(opts);

    if (result == 0) {
      request.sendPort.send({'success': true, 'errorCode': 0});
    } else {
      final errPtr = bindings.hls2mp4_error_string(result);
      final errMsg = errPtr.cast<Utf8>().toDartString();
      request.sendPort.send({
        'success': false,
        'errorMessage': errMsg,
        'errorCode': result,
      });
    }
  }
}

class _ConvertRequest {
  final String inputUrl;
  final String outputPath;
  final SendPort sendPort;
  final int timeoutMs;
  final int maxRetries;

  _ConvertRequest({
    required this.inputUrl,
    required this.outputPath,
    required this.sendPort,
    required this.timeoutMs,
    required this.maxRetries,
  });
}
