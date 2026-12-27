class BriansOfficeSuite < Formula
  desc "Zero-telemetry C++20 productivity suite with native BriansDB & IGDC compression"
  homepage "https://github.com/bcroner/BriansOfficeSuite"
  url "https://github.com/bcroner/BriansOfficeSuite/archive/refs/tags/v1.9.0.tar.gz"
  sha256 "f663ac261d90ccd994a7c336982bf8491ceb43887a46bd612feae262945bdc5e"
  license "GPL-3.0-or-later"
  head "https://github.com/bcroner/BriansOfficeSuite.git", branch: "main"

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
