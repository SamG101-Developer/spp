module;
#include <spp/macros.hpp>

export module spp.asts.utils.declared_type;
import spp.analyse.scopes.type_key;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);
use(spp::asts::meta, struct CompilerMetaData);

namespace spp::asts::utils {
  SPP_EXP_CLS struct DeclaredType;
}

/// The type a declaration gives ("cmp n: USize"): as it was
/// written, and what that resolved to. A "TypeRef" is the answer
/// for one scope; this is what every scope reads it from.
SPP_EXP_CLS struct spp::asts::utils::DeclaredType {
  /// The type as written, which analysis never changes: what an
  /// error points at, and what is printed. Null where there was
  /// none to write (a "use" import, a generic type parameter).
  Shared<TypeAst> Written;

  explicit DeclaredType(Shared<TypeAst> written);

  /// Resolve the type where the declaration is. A clone resolves
  /// what the declaration it was cloned from did, so that names
  /// mean what they did there.
  auto Resolve(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// "Resolve", with "Self" kept for each use to say what it is
  /// (a parameter's or a return type's, by each call).
  auto ResolveKeepingSelf(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Take a type that is resolved already: what an import names,
  /// or this one with "Self" pinned.
  auto ResolveAs(Shared<TypeAst> type) -> void;

  /// Make this an instance's: its type with the bindings applied,
  /// and the identity that has (null for one that does not key).
  auto Instantiate(Shared<TypeAst> type, analyse::scopes::TypeId id) -> void;

  /// Analyse the resolved type again where "sm" stands: once sups
  /// are attached, or in an instance.
  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The resolved type, or the written one until there is one. To
  /// use it as a type, ask "In".
  SPP_ATTR_NODISCARD auto Get() const -> Shared<TypeAst> const&;

  /// The type, read where "scope" reads it.
  SPP_ATTR_NODISCARD auto In(Scope const &scope) const -> TypeRef;

  /// The type's identity: an instance's own, else keyed in "scope",
  /// which must be where it is declared.
  SPP_ATTR_NODISCARD auto IdIn(Scope const &scope) const -> analyse::scopes::TypeId;

  /// An instance's identity ("Instantiate"). Null in a template.
  SPP_ATTR_NODISCARD auto InstanceId() const -> analyse::scopes::TypeId;

  /// A clone is not the instance this may be. It has a "Written" of
  /// its own, as a type caches what it was last read as.
  SPP_ATTR_NODISCARD auto Clone() const -> DeclaredType;

private:
  Shared<TypeAst> _Resolved;
  analyse::scopes::TypeId _InstanceId = nullptr;
};
