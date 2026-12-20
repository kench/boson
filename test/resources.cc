// Tests for finding the app's bundled files.

// Keep assert() active in every build type.
#undef NDEBUG
#include "resources.h"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace {

namespace fs = std::filesystem;

void Touch(const fs::path& path) {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << "x";
}

void TestResourceDirs() {
  const fs::path base = fs::path("app") / "bin";
  const auto dirs = ResourceDirs(base);
  assert(dirs.size() == 2);
  assert(dirs[0] == base);
  assert(dirs[1] == base / ".." / "share" / "boson");
}

void TestFindResource() {
  const fs::path root = fs::temp_directory_path() / "boson-test-resources";
  fs::remove_all(root);
  const fs::path bin = root / "bin";
  const fs::path font = fs::path("fonts") / "a.ttf";
  fs::create_directories(bin);

  // Missing everywhere.
  assert(!FindResource(bin, font));

  // Installed layout: bin/../share/boson.
  Touch(root / "share" / "boson" / font);
  assert(FindResource(bin, font) ==
         (root / "share" / "boson" / font).lexically_normal());

  // Next to the executable wins.
  Touch(bin / font);
  assert(FindResource(bin, font) == (bin / font).lexically_normal());

  // A folder with the file's name isn't a file.
  fs::create_directories(bin / "fonts" / "dir.ttf");
  assert(!FindResource(bin, fs::path("fonts") / "dir.ttf"));

  std::error_code error;
  fs::remove_all(root, error);
}

}  // namespace

int main() {
  TestResourceDirs();
  TestFindResource();
  std::puts("resources: all tests passed");
  return 0;
}
