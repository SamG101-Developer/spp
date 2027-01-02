module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.common_errors;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.class_attribute_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_prototype_ast;
import spp.asts.identifier_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::common_errors {
  /// Whether a written type names a generic parameter or "Self": a template's "T", or an instance's binding of it,
  /// spelled the same. Such a type is whatever binds it, so a value check is made where that is chosen.
  static auto WrittenWithAGn(TypeAst const &type, Scope const &scope) -> bool;

  /// The path ("r.pointer", "[].pointer") to a "NonNull" that filling a value of "ref" with zero would leave null, or
  /// none: through its attributes (those without a default value, which is used instead), an array's element type and
  /// a tuple's elements. It stops at a "RawBuf", whose zero (null, capacity 0) is a valid empty buffer, and at a
  /// generic parameter, which is checked once bound.
  static auto ZeroedNonNullPath(
    scopes::TypeRef const &ref, Scope const &scope, Set<scopes::TypeSymbol const*> &seen) -> Opt<Str>;

  /// Both "RequireUniqueNames", over either kind of name.
  template <typename T>
  static auto RaiseOnRepeat(Vec<T const*> const &names, StrView what) -> void;

  /// "outer" then "inner" as one path: an element ("[]...") joins without a dot.
  static auto JoinPath(Str const &outer, Str const &inner) -> Str;
}

auto spp::analyse::utils::common_errors::WrittenWithAGn(
  TypeAst const &type, Scope const &scope) -> bool {
  return type_predicates::AnyTypePart(type, [&scope](asts::TypeIdentifierAst const &part) {
    if (part.IsSelfType()) { return true; }
    auto const *const sym = scope.FindTypeSymbol(part);
    return sym != nullptr and (sym->Kind == scopes::TypeKind::GnTypeParam or sym->Kind == scopes::TypeKind::GnTypeArg);
  });
}

template <typename T>
auto spp::analyse::utils::common_errors::RaiseOnRepeat(
  Vec<T const*> const &names, const StrView what) -> void {
  for (auto i = 1uz; i < names.size(); ++i) {
    for (auto j = 0uz; j < i; ++j) {
      RaiseIf<errors::SppIdentifierDuplicateError>(*names[j] == *names[i], ERR_ARGS(*names[j], *names[i], what));
    }
  }
}

auto spp::analyse::utils::common_errors::RequireUniqueNames(
  Vec<IdentifierAst const*> const &names, const StrView what) -> void {
  RaiseOnRepeat(names, what);
}

auto spp::analyse::utils::common_errors::RequireUniqueNames(
  Vec<TypeAst const*> const &names, const StrView what) -> void {
  RaiseOnRepeat(names, what);
}

auto spp::analyse::utils::common_errors::JoinPath(
  Str const &outer, Str const &inner) -> Str {
  if (inner.empty()) { return outer; }
  if (outer.empty()) { return inner; }
  return inner.starts_with("[") ? outer + inner : outer + "." + inner;
}

auto spp::analyse::utils::common_errors::ZeroedNonNullPath(
  scopes::TypeRef const &ref, Scope const &scope, Set<scopes::TypeSymbol const*> &seen) -> Opt<Str> {
  using namespace asts::generate::common_types_precompiled;
  if (ref.Symbol == nullptr) { return Nullopt; }
  auto const *const sym = ref.Symbol->AsBound();
  if (sym == nullptr or sym->IsGn()) { return Nullopt; }
  if (ref.IsA(*NON_NULL, scope)) { return Str(); }
  if (ref.IsA(*RAW_BUF, scope)) { return Nullopt; }

  // A type met again further down (a recursive type, through a field the walk has not ruled out yet) adds nothing.
  if (not seen.insert(sym).second) { return Nullopt; }

  if (ref.IsA(*ARR, scope)) {
    const auto inner = ZeroedNonNullPath(sym->TypeArgRef("T"), scope, seen);
    return inner.has_value() ? Opt<Str>(JoinPath("[]", *inner)) : Nullopt;
  }
  if (type_predicates::IsTypeTuple(ref, scope)) {
    auto index = 0uz;
    for (auto const &elem : sym->TypeArgRefs()) {
      if (const auto inner = ZeroedNonNullPath(elem, scope, seen); inner.has_value()) {
        return JoinPath(std::to_string(index), *inner);
      }
      ++index;
    }
    return Nullopt;
  }
  for (auto const &[name, attr_ref, attr_scope] : type_members::GetAllAttrs(*sym)) {
    auto const *const attr_ast = type_members::AttrAstOf(*attr_scope, *name);
    if (attr_ast != nullptr and attr_ast->DefaultVal != nullptr) { continue; }
    if (const auto inner = ZeroedNonNullPath(attr_ref, scope, seen); inner.has_value()) {
      return JoinPath(name->Val, *inner);
    }
  }
  return Nullopt;
}

auto spp::analyse::utils::common_errors::RequireNoZeroedNonNull(
  TypeAst const &type, TypeAst const &written, Vec<asts::IdentifierAst const*> const &given, Ast const &at,
  Scope const &scope) -> void {
  using namespace asts::generate::common_types_precompiled;
  using errors::SppObjectInitializerNullPointerError;
  const auto ref = scopes::TypeRef::Of(type, scope);
  auto const *const sym = ref.Symbol != nullptr ? ref.Symbol->AsBound() : nullptr;
  if (sym == nullptr or sym->IsGn() or ref.IsA(*RAW_BUF, scope)) { return; }

  // No attributes: the value is all zero (an array, a "NonNull"). Otherwise each attribute left out without a default.
  auto seen = Set<scopes::TypeSymbol const*>();
  auto path = Opt<Str>();
  const auto attrs = type_members::GetAllAttrs(*sym);
  if (attrs.empty()) {
    path = ZeroedNonNullPath(ref, scope, seen);
  }
  else {
    seen.insert(sym);
    for (auto const &[name, attr_ref, attr_scope] : attrs) {
      const auto is_given = genex::any_of(given, [&name](auto const *x) { return *x == *name; });
      auto const *const attr_ast = type_members::AttrAstOf(*attr_scope, *name);
      if (is_given or (attr_ast != nullptr and attr_ast->DefaultVal != nullptr)) { continue; }
      if (const auto inner = ZeroedNonNullPath(attr_ref, scope, seen); inner.has_value()) {
        path = JoinPath(name->Val, *inner);
        break;
      }
    }
  }
  if (not path.has_value()) { return; }

  // The type as written, and for a generic parameter (in an instance) what it is bound to.
  auto type_text = written.ToString();
  if (WrittenWithAGn(written, scope)) { type_text += " (" + sym->FqName()->ToString() + ")"; }
  Raise<SppObjectInitializerNullPointerError>(ERR_ARGS(at, type_text, *path));
}

/// [CHECKED]
auto spp::analyse::utils::common_errors::RequirePrimary(
  ExpressionAst const &expr, ScopeManager const &sm,
  expr_utils::PrimaryExpressionOptions &&options) -> void {
  using errors::SppInvalidPrimaryExpressionError;

  // Throw an error if the result of the primary expression checker is false.
  RaiseIf<SppInvalidPrimaryExpressionError>(
    not expr_utils::IsPrimaryExprTypeValid(expr, sm, std::move(options)),
    ERR_ARGS(expr));
}

auto spp::analyse::utils::common_errors::RaiseMovedOutOfBorrow(
  Ast const &value, Opt<VariableSymbol const&> sym) -> void {
  auto const &borrowed_at = sym.has_value() and sym->MemInfo->AstBorrowed != nullptr
    ? *sym->MemInfo->AstBorrowed
    : value;
  Raise<errors::SppMoveFromBorrowedMemoryError>(ERR_ARGS(value, borrowed_at, borrowed_at));
}

auto spp::analyse::utils::common_errors::RequireBool(
  ExpressionAst &expr, const StrView what, ScopeManager &sm, CompilerMetaData &meta) -> void {
  if (type_predicates::IsTypeBool(expr.InferTypeRef(sm, meta), *sm.CurrentScope)) { return; }

  // Held, not passed through: the error binds its arguments by reference.
  const auto expr_type = expr.InferType(sm, meta);
  Raise<errors::SppExpressionNotBooleanError>(ERR_ARGS(expr, *expr_type, what));
}

/// [CHECKED]
auto spp::analyse::utils::common_errors::RequireNotBorrowed(
  TypeAst const &type, Ast const &at, const StrView what,
  ScopeManager const &sm, const bool deep) -> void {
  // Map into the other overload, using the "type" as the "shown" type.
  RequireNotBorrowed(type, at, type, what, sm, deep);
}

/// [CHECKED]
auto spp::analyse::utils::common_errors::RequireNotBorrowed(
  TypeAst const &type, Ast const &at, Ast const &shown, const StrView what,
  ScopeManager const &sm, const bool deep) -> void {
  using errors::SppSecondClassBorrowViolationError;

  // Throw an error if the result of the type-borrowed checker is false.
  RaiseIf<SppSecondClassBorrowViolationError>(
    type_predicates::IsTypeBorrowed(type, *sm.CurrentScope, deep),
    ERR_ARGS(at, shown, what));
}

auto spp::analyse::utils::common_errors::RequireNoDynByValue(
  TypeAst const &type, Ast const &at, const StrView what, Scope const &scope, const bool judge_substituted,
  Opt<TypeAst const&> written) -> void {
  using errors::SppUnsizedTypeByValueError;
  if (not judge_substituted and WrittenWithAGn(written.has_value() ? *written : type, scope)) { return; }
  auto ref = scopes::TypeRef::Of(type, scope);
  if (ref.IsBorrowed()) {
    ref = ref.WithoutConvention();
    if (type_predicates::IsTypeDyn(ref, scope)) { return; }
  }
  const auto held = type_members::FindDynHeldByValue(ref, scope);
  if (held.Symbol == nullptr) { return; }
  const auto held_ast = held.AstIn(scope);
  Raise<SppUnsizedTypeByValueError>(ERR_ARGS(at, *held_ast, what));
}

auto spp::analyse::utils::common_errors::RequireNotAbstractByValue(
  TypeAst const &type, Ast const &at, Scope const &scope, const bool judge_substituted,
  Opt<TypeAst const&> written) -> void {
  using errors::SppAbstractTypeUseError;
  if (not judge_substituted and WrittenWithAGn(written.has_value() ? *written : type, scope)) { return; }
  const auto ref = scopes::TypeRef::Of(type, scope).WithoutConvention();
  if (ref.Symbol == nullptr or not type_predicates::IsTypeConcrete(ref)) { return; }

  // Abstract while a method is left unimplemented. A bad override is the cause
  // of that, so is reported instead: a recovering compile carries on past it.
  const auto abstract = type_members::FindHeldByValue(ref, scope, [](scopes::TypeRef const &held) {
    auto const *const linked = held.Symbol->LinkedScope;
    if (linked == nullptr or type_members::GetUnimplementedAbstractMethods(*linked).empty()) { return false; }
    type_members::QueryOverrides(*linked);
    return not type_members::HasBadOverride(*linked);
  });
  if (abstract.Symbol == nullptr) { return; }
  const auto left = type_members::GetUnimplementedAbstractMethods(*abstract.Symbol->LinkedScope);
  Raise<SppAbstractTypeUseError>(ERR_ARGS(at, *left[0]));
}

auto spp::analyse::utils::common_errors::RequireHoldableByValue(
  TypeAst const &type, Ast const &at, const StrView what, Scope const &scope, asts::meta::CompilerMetaData const &meta,
  const bool judge_substituted, Opt<TypeAst const&> written) -> void {
  RequireNoDynByValue(type, at, what, scope, judge_substituted, written);
  if (meta.Depth == asts::meta::TypeDepth::kCheck) {
    RequireNotAbstractByValue(type, at, scope, judge_substituted, written);
  }
}

/// [CHECKED]
auto spp::analyse::utils::common_errors::RequireNotRefBorrow(
  scopes::TypeRef const &ref, Ast const &value, const asts::Site mutator)
  -> void {
  RaiseIf<errors::SppInvalidMutationError>(
    ref.IsBorrowed() and ref.Conv == asts::ConventionTag::REF,
    ERR_ARGS(value, mutator, value, "immutable borrow"));
}

auto spp::analyse::utils::common_errors::RequireMutablyBorrowable(
  VariableSymbol const &sym, Ast const &mutator, ScopeManager const &sm)
  -> void {
  // Get the convention off of the symbol's type.
  using errors::SppInvalidMutationError;
  const auto c = sym.Type != nullptr ? sym.Type->GetConvention() : nullptr;
  const auto is_conv_mut = c != nullptr and *c == asts::ConventionTag::MUT;
  const auto is_conv_ref = c != nullptr and *c == asts::ConventionTag::REF;

  // For a symbol to be mutably borrowed, it must either be a mutable borrow
  // itself, or the symbol must be mutable.
  RaiseIf<SppInvalidMutationError>(
    not sym.IsMutable and not is_conv_mut,
    ERR_ARGS(
      *sym.Name, mutator,
      memory_state::StateOf(*sm.CurrentScope, sym).AstInitialization,
      "immutable symbol"));

  // Immutable borrows, even if their symbol is mutable, cannot be borrowed
  // mutably.
  RaiseIf<SppInvalidMutationError>(
    sym.MemInfo->AstBorrowed and is_conv_ref,
    ERR_ARGS(
      *sym.Name, mutator, *sym.MemInfo->AstBorrowed, "immutable borrow"));
}
