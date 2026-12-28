module;
#include <spp/macros.hpp>

export module spp.analyse.utils.held_back;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.type_key;
import spp.utils.functions;
import spp.utils.types;
import std;


use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, TypeId);

/// Declarations naming a type that holds a value no key can read yet
/// ("Box[own(3_u32)]" in a signature, before any function can be called). Such
/// a type is not made, as what it is made under would not be what it is; the
/// declaration puts itself off ("on_demand::DeclPart::PutOff"), and is asked for
/// once values can be read.
namespace spp::analyse::utils::held_back {
  /// Whether a value that cannot be read yet holds back what names it: until
  /// stage 7, but in a header ("MakeInHeader").
  SPP_EXP_FUN auto CanHoldBack() -> bool;

  /// Whether "id" holds a value that cannot be read yet.
  SPP_EXP_FUN auto IsPending(TypeId id) -> bool;
  SPP_EXP_FUN auto IsPending(CompId id) -> bool;

  /// Nothing is pending while a written "sup" block's head and super class are
  /// analysed (if "in_header"): they are matched as blocks are attached, so are
  /// made as they key then.
  /// Todo: so a value they hold that is read later matches nothing (bug 107).
  SPP_EXP_FUN auto MakeInHeader(bool in_header = true) -> spp::utils::functions::ScopedAssign<bool>;
}
