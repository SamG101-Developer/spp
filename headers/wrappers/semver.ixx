module;
#include <semver.hpp>

/// The semver module parses and orders spp's own release versions (SemVer
/// 2.0.0), for "spp self update".
export module semver;

export namespace semver {
  using ::semver::version;
  using ::semver::parse;
  using ::semver::operator==;
  using ::semver::operator<=>;
}
