module;
#include <spp/macros.hpp>

export module spp.asts.meta.type_depth;

use(spp::asts::meta, enum class TypeDepth);

/// How much is wanted of a type as it is analysed, each with what
/// is before it.
SPP_EXP_CLS enum class spp::asts::meta::TypeDepth {
  /// What its name is only: names are still being brought in, or an
  /// alias is being read as it is looked up.
  kNames,

  /// What a substituted type is: it was resolved and checked where
  /// it is written, whose names may not be found where it is read.
  kReread,

  /// What a type written here is, its values worked out: whatever
  /// asks for that comes back to check it ("on_demand::DeclPart").
  kResolve,

  /// That it is allowed: its arguments' constraints, and no borrow,
  /// pack or abstract type where there can be none.
  kCheck,
};
