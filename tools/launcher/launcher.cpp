// Forlon Hope launcher: compiles the game with CMake if needed, then starts it.
//
//   ForlonHope(.exe) [--rebuild] [game arguments...]
//
// Search order for the game executable:
//   build/forlon_hope(.exe), build/Release/forlon_hope.exe, bin/forlon_hope(.exe)
// If none exists, or the sources are newer than the build, the game is (re)compiled with CMake.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;

#ifdef _WIN32
static const char* kExe = "forlon_hope.exe";
#else
static const char* kExe = "forlon_hope";
#endif

static fs::path SelfDir(const char* argv0) {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n > 0) return fs::path(buf).parent_path();
#else
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) return p.parent_path();
#endif
    return fs::absolute(fs::path(argv0)).parent_path();
}

static bool IsRoot(const fs::path& p) { return fs::exists(p / "CMakeLists.txt") && fs::exists(p / "data" / "countries.json"); }

static fs::path FindRoot(const fs::path& start) {
    fs::path p = start;
    for (int i = 0; i < 5 && !p.empty(); ++i) {
        if (IsRoot(p)) return p;
        if (p == p.parent_path()) break;
        p = p.parent_path();
    }
    if (IsRoot(fs::current_path())) return fs::current_path();
    return {};
}

static std::string Quote(const fs::path& p) { return "\"" + p.string() + "\""; }

static int Run(const std::string& cmd) {
    std::cout << "> " << cmd << std::endl;
#ifdef _WIN32
    // cmd.exe strips the outer quotes of the whole line
    return std::system(("\"" + cmd + "\"").c_str());
#else
    return std::system(cmd.c_str());
#endif
}

static bool HaveCMake() {
#ifdef _WIN32
    return std::system("cmake --version >NUL 2>&1") == 0;
#else
    return std::system("cmake --version >/dev/null 2>&1") == 0;
#endif
}

static fs::file_time_type NewestSource(const fs::path& root) {
    fs::file_time_type newest{};
    std::error_code ec;
    for (const char* dir : {"src"}) {
        for (auto it = fs::recursive_directory_iterator(root / dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file()) continue;
            auto ext = it->path().extension().string();
            if (ext == ".cpp" || ext == ".h" || ext == ".hpp") newest = std::max(newest, it->last_write_time());
        }
    }
    if (fs::exists(root / "CMakeLists.txt")) newest = std::max(newest, fs::last_write_time(root / "CMakeLists.txt"));
    return newest;
}

static void Pause() {
    std::cout << "\nPress Enter to close..." << std::endl;
    std::cin.get();
}

int main(int argc, char** argv) {
    std::cout << "=== Forlon Hope launcher ===" << std::endl;
    bool rebuild = false;
    std::vector<std::string> passArgs;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--rebuild") rebuild = true;
        else passArgs.push_back(a);
    }

    fs::path root = FindRoot(SelfDir(argv[0]));
    if (root.empty()) {
        std::cerr << "Could not find the game folder (CMakeLists.txt and data/). Put the launcher in the game folder." << std::endl;
        Pause();
        return 1;
    }
    fs::path build = root / "build";
    std::vector<fs::path> candidates = {build / kExe, build / "Release" / kExe, root / "bin" / kExe};
    fs::path game;
    for (auto& c : candidates)
        if (fs::exists(c)) { game = c; break; }

    bool cmake = HaveCMake();
    bool builtHere = !game.empty() && game.parent_path() != root / "bin";
    bool stale = builtHere && fs::last_write_time(game) < NewestSource(root);
    if (game.empty() || rebuild || stale) {
        if (!cmake) {
            if (game.empty()) {
                std::cerr << "\nThe game has not been compiled yet and CMake was not found.\n"
                             "Install CMake (https://cmake.org/download/) and a C++ compiler:\n"
                             "  Windows: Visual Studio 2022 (Desktop development with C++) or MinGW-w64\n"
                             "  Linux:   sudo apt install cmake g++ libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev\n"
                             "  macOS:   xcode-select --install && brew install cmake\n"
                             "Then start this launcher again."
                          << std::endl;
                Pause();
                return 1;
            }
            std::cout << "Sources changed but CMake is not available - starting the existing build." << std::endl;
        } else {
            std::cout << (game.empty() ? "The game has not been compiled yet. Compiling now (this takes a few minutes the first time)..."
                                       : "Sources changed - recompiling...")
                      << std::endl;
            if (!fs::exists(build / "CMakeCache.txt")) {
                if (Run("cmake -S " + Quote(root) + " -B " + Quote(build) + " -DCMAKE_BUILD_TYPE=Release") != 0) {
                    std::cerr << "CMake configuration failed." << std::endl;
                    Pause();
                    return 1;
                }
            }
            if (Run("cmake --build " + Quote(build) + " --config Release --parallel") != 0) {
                std::cerr << "Compilation failed." << std::endl;
                Pause();
                return 1;
            }
            game.clear();
            for (auto& c : candidates)
                if (fs::exists(c)) { game = c; break; }
            if (game.empty()) {
                std::cerr << "Compilation finished but the game executable was not found." << std::endl;
                Pause();
                return 1;
            }
        }
    }

    std::cout << "Starting " << game.string() << std::endl;
    fs::current_path(root);
    std::string cmd = Quote(game);
    for (auto& a : passArgs) cmd += " \"" + a + "\"";
    int rc = Run(cmd);
    if (rc != 0) {
        std::cerr << "The game exited with code " << rc << "." << std::endl;
        Pause();
    }
    return rc;
}
