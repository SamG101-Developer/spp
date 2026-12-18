import spp.fuzz.targets;
import std;

/// libFuzzer's entry for the target "SPP_FUZZ_TARGET" names, found once; a name with no target stops at the first
/// input rather than fuzzing nothing.
extern "C" auto LLVMFuzzerTestOneInput(const std::uint8_t *data, const std::size_t size) -> int {
  static const auto target = [] {
    for (auto const &[name, fn] : spp::fuzz::Targets()) {
      if (name == SPP_FUZZ_TARGET) { return fn; }
    }
    std::println(std::cerr, "no fuzz target named '{}'", SPP_FUZZ_TARGET);
    std::abort();
  }();
  target({data, size});
  return 0;
}
