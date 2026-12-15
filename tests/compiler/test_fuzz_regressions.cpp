#include "test_macros.hpp"

import spp.fuzz.targets;
import spp.utils.types;
import genex;
import std;

// Every input in "tests/fuzz/regressions/<target>/", each a fuzzer finding once, replayed through its target with no
// mutation, so a fixed crash, hang or sanitizer report stays fixed. Every lane runs it; the nightly sanitizer lane
// runs it sanitized. Paths are from the cwd, as "test_boot" resolves "tests/test_outputs".

namespace {
  constexpr auto kLimit = std::chrono::seconds(10);

  auto ReadBytes(spp::Path const &path) -> spp::Vec<std::uint8_t> {
    auto file = std::ifstream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  }

  /// Run "target" over "input", aborting the process with the input's name if it is still running after "kLimit":
  /// a hang cannot be stopped in-process, and a test that never returns names nothing.
  auto RunWithin(spp::fuzz::Target target, spp::Span<const std::uint8_t> input, spp::Str const &name) -> void {
    auto lock = std::mutex();
    auto finished = std::condition_variable();
    auto done = false;
    auto watchdog = std::thread([&] {
      auto guard = std::unique_lock(lock);
      if (not finished.wait_for(guard, kLimit, [&] { return done; })) {
        std::println(std::cerr, "fuzz regression {} still running after {}", name, kLimit);
        std::abort();
      }
    });
    target(input);
    {
      auto guard = std::lock_guard(lock);
      done = true;
    }
    finished.notify_one();
    watchdog.join();
  }
}

TEST(SppFuzzRegressions, test_replay_every_input) {
  const auto root = std::filesystem::current_path() / "../../tests/fuzz/regressions";
  ASSERT_TRUE(std::filesystem::is_directory(root)) << root << " not found";

  auto replayed = 0;
  for (auto const &folder : std::filesystem::directory_iterator(root)) {
    const auto target_name = folder.path().filename().string();
    const auto targets = spp::fuzz::Targets();
    const auto target = genex::find_if(targets, [&](auto const &entry) { return entry.first == target_name; });
    if (target == targets.end()) {
      ADD_FAILURE() << "no fuzz target named '" << target_name << "' for " << folder.path();
      continue;
    }

    for (auto const &input : std::filesystem::directory_iterator(folder.path())) {
      const auto name = target_name + "/" + input.path().filename().string();
      SCOPED_TRACE(name);
      const auto bytes = ReadBytes(input.path());
      RunWithin(target->second, bytes, name);
      ++replayed;
    }
  }
  EXPECT_GT(replayed, 0) << "no inputs under " << root;
}
