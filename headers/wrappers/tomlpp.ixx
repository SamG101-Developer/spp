module;
#define TOML_HEADER_ONLY 0
#include <toml++/toml.hpp>

/// The tomlplusplus library is used for the spp.toml configuration file that
/// tunes the compilation.
export module tomlpp;

export namespace toml {
  using ::toml::parse_file;
  using ::toml::node;
  using ::toml::table;
  using ::toml::array;
  using ::toml::parse_result;
}
