module;
#include <spp/macros.hpp>

export module spp.analyse.utils.self_type;
import spp.analyse.scopes.type_key;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.declared_type;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct TypeAst);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::self_type {
  /// "type" with "Self" read as "self": parameter 0 bound to it
  /// ("scopes::BindSelf"), both read in "scope", then analysed
  /// through "sm" when it is given. A plain, non-analysed clone
  /// where "self" is null or "type" names no "Self": only a type
  /// that had a "Self" replaced is analysed here, so a written
  /// type is not analysed at a point its owner has not chosen,
  /// and a "Self" left standing for want of an enclosing type is
  /// reported by whoever does analyse it.
  SPP_EXP_FUN auto SubstituteSelf(
    TypeAst const &type, Opt<TypeAst const&> self, Scope const &scope,
    Opt<ScopeManager&> sm = Nullopt, Opt<CompilerMetaData&> meta = Nullopt) -> Shared<TypeAst>;

  /// "SubstituteSelf" by identity: an instance's own, else the
  /// type keyed in "declared_in" when it names "Self" - each with
  /// "Self" read as "self" ("scopes::SubstituteSelfId"). Null, out
  /// of an instance, when there is no "self", nowhere to key the
  /// type, or it names no "Self".
  SPP_EXP_FUN auto TypeIdWithSelf(
    asts::utils::DeclaredType const &type, Opt<Scope const&> declared_in,
    TypeId self) -> TypeId;

  /// The symbol for the special "Self" type, defined in
  /// "defined_in" and standing for the type "linked_scope" is.
  SPP_EXP_FUN auto MakeSelfTypeSymbol(
    Opt<Scope&> linked_scope, Scope &defined_in,
    std::size_t pos) -> Shared<TypeSymbol>;

  /// Add a "Self" symbol to "defined_in", standing for the type
  /// "linked_scope" is (nothing if it is null). Done as early as
  /// possible, making "Self" resolvable.
  SPP_EXP_FUN auto AddSelfTypeSymbol(
    Scope &defined_in, Opt<Scope&> linked_scope, std::size_t pos) -> void;

  /// Register "Self" as what "name" names: a class prototype's own name, or a block's type once qualified (through an
  /// alias, its target). A "$" mock registers none.
  SPP_EXP_FUN auto RegisterSelf(
    TypeAst const &name, ScopeManager &sm) -> void;

  /// Stage 3: register a provisional "Self" before any alias in the block is resolved, so that one naming it has
  /// something to resolve to. The name is not qualified yet, so its head symbol answers; a name that does not
  /// resolve registers none (the stage qualifying it reports it). "LoadTarget" replaces it.
  SPP_EXP_FUN auto RegisterProvisionalSelf(
    TypeAst const &name, ScopeManager &sm) -> void;
}
