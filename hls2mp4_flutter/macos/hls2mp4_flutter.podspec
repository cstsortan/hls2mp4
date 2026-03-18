Pod::Spec.new do |s|
  s.name             = 'hls2mp4_flutter'
  s.version          = '0.0.1'
  s.summary          = 'HLS to MP4 converter Flutter plugin'
  s.description      = 'Flutter FFI plugin wrapping the hls2mp4 C library'
  s.homepage         = 'https://github.com/cstsortan/hls2mp4'
  s.license          = { :file => '../LICENSE' }
  s.author           = { 'Christos Tsortanidis' => 'tsortanidis.ch@gmail.com' }

  s.source           = { :path => '.' }
  s.source_files     = 'Classes/**/*'
  s.dependency 'FlutterMacOS'
  s.frameworks = 'Security'

  s.platform = :osx, '10.14'
  s.pod_target_xcconfig = {
    'DEFINES_MODULE' => 'YES',
    'HEADER_SEARCH_PATHS' => [
      '"$(PODS_TARGET_SRCROOT)/../src/include"',
      '"$(PODS_TARGET_SRCROOT)/../src/src"',
      '"$(PODS_TARGET_SRCROOT)/../src/third_party"',
    ].join(' '),
    'OTHER_LDFLAGS' => '-lcurl',
    'GCC_C_LANGUAGE_STANDARD' => 'c99',
  }
  s.swift_version = '5.0'
end
