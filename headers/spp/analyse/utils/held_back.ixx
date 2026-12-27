module;
#include <spp/macros.hpp>

export module spp.analyse.utils.held_back;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.type_key;
import spp.utils.functions;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::asts, struct Ast);
use(spp::asts::meta, struct CompilerMetaData);

use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, TypeId);

/// Declarations naming a type that holds a value no key can read yet
/// ("Box[own(3_u32)]" in a signature, before any function can be called). Such
/// a type is not made, as what it is made under would not be what it is; the
/// declaration is held back, and settled once, before any body is analysed.
namespace spp::analyse::utils::held_back {
  /// Whether a value that cannot be read yet holds back what names it: until
  /// "SettleAll", but in a header ("MakeInHeader").
  SPP_EXP_FUN auto CanHoldBack() -> bool;

  /// Whether "id" holds a value that cannot be read yet.
  SPP_EXP_FUN auto IsPending(TypeId id) -> bool;
  SPP_EXP_FUN auto IsPending(CompId id) -> bool;

  /// Nothing is pending while a written "sup" block's head and super class are
  /// analysed (if "in_header"): they are matched as blocks are attached, so are
  /// made as they key then.
  /// Todo: so a value they hold that is read later matches nothing (bug 107).
  SPP_EXP_FUN auto MakeInHeader(bool in_header = true) -> spp::utils::functions::ScopedAssign<bool>;

  /// Hold back what is left of "decl" ("settle"), run in a manager at "scope",
  /// at the stage "meta" is at.
  SPP_EXP_FUN auto HoldBack(
    Ast const &decl, Scope &scope, CompilerMetaData const &meta, Func<void(ScopeManager &, CompilerMetaData &)> settle) -> void;

  /// Settle "decl" now, if it is held back: a value being read needs it.
  SPP_EXP_FUN auto Settle(Ast const &decl, ScopeManager const &sm) -> void;

  /// Settle every declaration held back, in the order they were.
  SPP_EXP_FUN auto SettleAll(ScopeManager const &sm) -> void;

  /// Forget what an earlier compile in this process held back.
  SPP_EXP_FUN auto Clear() -> void;
}
