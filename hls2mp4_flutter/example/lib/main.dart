import 'dart:io';

import 'package:flutter/material.dart';
import 'package:hls2mp4_flutter/hls2mp4_flutter.dart';
import 'package:open_file/open_file.dart';
import 'package:path_provider/path_provider.dart';

void main() {
  runApp(const MyApp());
}

class VideoEntry {
  final String label;
  final String url;

  const VideoEntry(this.label, this.url);
}

const _videos = [
  VideoEntry('tears_of_steel',
      'https://demo.unified-streaming.com/k8s/features/stable/video/tears-of-steel/tears-of-steel.ism/.m3u8'),
  VideoEntry('fmp4_bipbop',
      'https://devstreaming-cdn.apple.com/videos/streaming/examples/img_bipbop_adv_example_fmp4/master.m3u8'),
  VideoEntry('tears_of_steel_mp4',
      'https://demo.unified-streaming.com/k8s/features/stable/video/tears-of-steel/tears-of-steel.mp4/.m3u8'),
  VideoEntry('live_akamai_1',
      'https://cph-p2p-msl.akamaized.net/hls/live/2000341/test/master.m3u8'),
  VideoEntry('live_akamai_2',
      'https://moctobpltc-i.akamaihd.net/hls/live/571329/eight/playlist.m3u8'),
  VideoEntry('dolby_stereo',
      'http://d3rlna7iyyu8wu.cloudfront.net/skip_armstrong/skip_armstrong_stereo_subs.m3u8'),
  VideoEntry('dolby_multichannel',
      'http://d3rlna7iyyu8wu.cloudfront.net/skip_armstrong/skip_armstrong_multichannel_subs.m3u8'),
  VideoEntry('dolby_multilang',
      'http://d3rlna7iyyu8wu.cloudfront.net/skip_armstrong/skip_armstrong_multi_language_subs.m3u8'),
  VideoEntry('azure_promo_1',
      'http://amssamples.streaming.mediaservices.windows.net/91492735-c523-432b-ba01-faba6c2206a2/AzureMediaServicesPromo.ism/manifest(format=m3u8-aapl)'),
  VideoEntry('azure_promo_2',
      'http://amssamples.streaming.mediaservices.windows.net/69fbaeba-8e92-4740-aedc-ce09ae945073/AzurePromo.ism/manifest(format=m3u8-aapl)'),
  VideoEntry('azure_4k',
      'http://amssamples.streaming.mediaservices.windows.net/634cd01c-6822-4630-8444-8dd6279f94c6/CaminandesLlamaDrama4K.ism/manifest(format=m3u8-aapl)'),
];

enum VideoState { idle, converting, done, error }

class VideoStatus {
  final VideoState state;
  final double progress;
  final String? outputPath;
  final String? errorMessage;

  const VideoStatus({
    this.state = VideoState.idle,
    this.progress = 0.0,
    this.outputPath,
    this.errorMessage,
  });
}

class MyApp extends StatelessWidget {
  const MyApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'HLS to MP4',
      theme: ThemeData(
        colorSchemeSeed: Colors.blue,
        useMaterial3: true,
      ),
      home: const VideoListPage(),
    );
  }
}

class VideoListPage extends StatefulWidget {
  const VideoListPage({super.key});

  @override
  State<VideoListPage> createState() => _VideoListPageState();
}

class _VideoListPageState extends State<VideoListPage> {
  final Map<String, VideoStatus> _statuses = {};
  String? _outputDir;

  @override
  void initState() {
    super.initState();
    _initOutputDir();
  }

  Future<void> _initOutputDir() async {
    final dir = await getApplicationDocumentsDirectory();
    final outputDir = Directory('${dir.path}/hls2mp4_output');
    if (!await outputDir.exists()) {
      await outputDir.create(recursive: true);
    }
    setState(() => _outputDir = outputDir.path);
  }

  Future<void> _convert(VideoEntry video) async {
    if (_outputDir == null) return;

    final outputPath = '$_outputDir/${video.label}.mp4';

    setState(() {
      _statuses[video.label] = const VideoStatus(
        state: VideoState.converting,
        progress: 0.0,
      );
    });

    final result = await Hls2Mp4Converter.convert(
      inputUrl: video.url,
      outputPath: outputPath,
      timeoutMs: 30000,
      maxRetries: 3,
      onProgress: (p) {
        setState(() {
          _statuses[video.label] = VideoStatus(
            state: VideoState.converting,
            progress: p.fraction,
          );
        });
      },
    );

    setState(() {
      if (result.success) {
        _statuses[video.label] = VideoStatus(
          state: VideoState.done,
          outputPath: outputPath,
        );
      } else {
        _statuses[video.label] = VideoStatus(
          state: VideoState.error,
          errorMessage: result.errorMessage ?? 'Unknown error',
        );
      }
    });
  }

  void _openFile(String path) {
    OpenFile.open(path);
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('HLS to MP4 Converter')),
      body: _outputDir == null
          ? const Center(child: CircularProgressIndicator())
          : ListView.builder(
              itemCount: _videos.length,
              padding: const EdgeInsets.all(8),
              itemBuilder: (context, index) {
                final video = _videos[index];
                final status =
                    _statuses[video.label] ?? const VideoStatus();

                return Card(
                  margin: const EdgeInsets.symmetric(vertical: 4),
                  child: Padding(
                    padding: const EdgeInsets.all(12),
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          video.label,
                          style: Theme.of(context).textTheme.titleMedium,
                        ),
                        const SizedBox(height: 8),
                        if (status.state == VideoState.converting) ...[
                          LinearProgressIndicator(value: status.progress),
                          const SizedBox(height: 4),
                          Text(
                            '${(status.progress * 100).toStringAsFixed(0)}%',
                            style: Theme.of(context).textTheme.bodySmall,
                          ),
                        ],
                        if (status.state == VideoState.error)
                          Text(
                            status.errorMessage ?? 'Error',
                            style: TextStyle(
                              color: Theme.of(context).colorScheme.error,
                            ),
                          ),
                        const SizedBox(height: 8),
                        Row(
                          children: [
                            FilledButton.icon(
                              onPressed:
                                  status.state == VideoState.converting
                                      ? null
                                      : () => _convert(video),
                              icon: Icon(
                                status.state == VideoState.done
                                    ? Icons.refresh
                                    : Icons.download,
                              ),
                              label: Text(
                                status.state == VideoState.done
                                    ? 'Reconvert'
                                    : 'Convert',
                              ),
                            ),
                            const SizedBox(width: 8),
                            if (status.state == VideoState.done)
                              OutlinedButton.icon(
                                onPressed: () =>
                                    _openFile(status.outputPath!),
                                icon: const Icon(Icons.play_arrow),
                                label: const Text('Open'),
                              ),
                          ],
                        ),
                      ],
                    ),
                  ),
                );
              },
            ),
    );
  }
}
