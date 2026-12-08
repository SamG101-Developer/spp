module;
#include <magic_enum/magic_enum.hpp>

/// The magic_enum module is used for getting the names of enum values typically
/// when they are being used in error messages.
export module magic_enum;

export namespace magic_enum {
  using ::magic_enum::case_insensitive;
  using ::magic_enum::enum_cast;
  using ::magic_enum::enum_count;
  using ::magic_enum::enum_entries;
  using ::magic_enum::enum_name;
  using ::magic_enum::enum_values;
}
