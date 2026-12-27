class BriansOfficeSuite < Formula
  desc "Zero-telemetry C++20 productivity suite with native BriansDB & IGDC compression"
  homepage "https://github.com"
  url "https://github.com"
  sha256 "3b6f1664b258092d4cac49ca8cea7cf88808754787d0a1513225161d4e6141ea"
  license "GPL-3.0-or-later"
  head "https://github.com", branch: "main"

  depends_on "cmake" => :build
  depends_on "openssl@3"
  depends_on "sdl2" => :recommended

  def install
    system "cmake", "-S", ".", "-B", "build",
           "-DBOS_USE_SYSTEM_BRIANSDB=OFF",
           "-DBOS_BUILD_MACOS_BUNDLE=ON",
           *std_cmake_args
    system "cmake", "--build", "build", "-j#{ENV.make_jobs}"
    system "cmake", "--install", "build"

    # Also expose a CLI symlink to the GUI executable inside bin/
    bin.write_exec_script "#{prefix}/Applications/BriansOfficeSuite.app/Contents/MacOS/BriansOfficeSuite"
  end

  def caveats
    <<~EOS
      To add BriansOfficeSuite.app to your macOS Applications folder and Spotlight:
        ln -sf "#{opt_prefix}/Applications/BriansOfficeSuite.app" /Applications/BriansOfficeSuite.app
    EOS
  end

  test do
    system "#{bin}/bos-cli", "--help"
    system "#{prefix}/Applications/BriansOfficeSuite.app/Contents/MacOS/BriansOfficeSuite", "--headless"
  end
end
