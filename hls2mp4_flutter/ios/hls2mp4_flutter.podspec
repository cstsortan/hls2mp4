Pod::Spec.new do |s|
  s.name             = 'hls2mp4_flutter'
  s.version          = '0.0.1'
  s.summary          = 'HLS to MP4 converter Flutter plugin'
  s.description      = 'Flutter FFI plugin wrapping the hls2mp4 C library'
  s.homepage         = 'http://example.com'
  s.license          = { :file => '../LICENSE' }
  s.author           = { 'Author' => 'email@example.com' }

  s.source           = { :path => '.' }
  s.source_files     = 'Classes/**/*'
  s.dependency 'Flutter'
  s.dependency 'curl', '~> 8.5.0'
  s.dependency 'mbedTLS', '~> 2.14.1'
  s.platform = :ios, '13.0'
  s.static_framework = true

  s.pod_target_xcconfig = {
    'DEFINES_MODULE' => 'YES',
    'EXCLUDED_ARCHS[sdk=iphonesimulator*]' => 'i386',
    'HEADER_SEARCH_PATHS' => [
      '"$(PODS_TARGET_SRCROOT)/../src/include"',
      '"$(PODS_TARGET_SRCROOT)/../src/src"',
      '"$(PODS_TARGET_SRCROOT)/../src/third_party"',
    ].join(' '),
    'GCC_C_LANGUAGE_STANDARD' => 'c99',
  }
  # Prevent the linker from dead-stripping FFI symbols only referenced from Dart
  s.user_target_xcconfig = {
    'OTHER_LDFLAGS' => '-ObjC -all_load',
  }
  s.swift_version = '5.0'
end
