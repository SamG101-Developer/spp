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
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_prototype_ast;
import spp.asts.identifier_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::common_errors {
  /// Whether a written type names a generic parameter or "Self": a template's "T", or an instance's binding of it,
  /// spelled the same. Such a type is whatever binds it, so a value check is made where that is chosen.
  static auto WrittenWithAGn(TypeAst const &type, Scope const &scope) -> bool;
}

auto spp::analyse::utils::common_errors::WrittenWithAGn(
  TypeAst const &type, Scope const &scope) -> bool {
  return type_predicates::AnyTypePart(type, [&scope](asts::TypeIdentifierAst const &part) {
    if (part.IsSelfType()) { return true; }
    auto const *const sym = scope.FindTypeSymbol(&part);
    return sym != nullptr and (sym->Kind == scopes::TypeKind::GnTypeParam or sym->Kind == scopes::TypeKind::GnTypeArg);
  });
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
  Ast const &value, VariableSymbol const *sym) -> void {
  auto const &borrowed_at = sym != nullptr and sym->MemInfo->AstBorrowed != nullptr
    ? *sym->MemInfo->AstBorrowed
    : value;
  Raise<errors::SppMoveFromBorrowedMemoryError>(ERR_ARGS(value, borrowed_at, borrowed_at));
}

auto spp::analyse::utils::common_errors::RequireBool(
  ExpressionAst &expr, const StrView what, ScopeManager *sm, CompilerMetaData *meta) -> void {
  if (type_predicates::IsTypeBool(expr.InferTypeRef(sm, meta), *sm->CurrentScope)) { return; }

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
  TypeAst const *written) -> void {
  using errors::SppUnsizedTypeByValueError;
  if (not judge_substituted and WrittenWithAGn(written != nullptr ? *written : type, scope)) { return; }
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
  TypeAst const *written) -> void {
  using errors::SppAbstractTypeUseError;
  if (not judge_substituted and WrittenWithAGn(written != nullptr ? *written : type, scope)) { return; }
  const auto ref = scopes::TypeRef::Of(type, scope).WithoutConvention();
  if (ref.Symbol == nullptr or not type_predicates::IsTypeConcrete(ref)) { return; }

  // Abstract while a method is left unimplemented, unless only an error already reported left it so (a recovering
  // compile): the use would repeat that error.
  const auto unexplained = [](Scope const &type_scope) {
    return type_members::GetUnimplementedAbstractMethods(type_scope)
      | genex::views::filter([&](auto const *fn) { return not type_members::IsLeftUnimplementedByAnError(type_scope, *fn); })
      | genex::to<Vec>();
  };
  const auto abstract = type_members::FindHeldByValue(ref, scope, [&unexplained](scopes::TypeRef const &held) {
    auto const *const linked = held.Symbol->LinkedScope;
    return linked != nullptr and not unexplained(*linked).empty();
  });
  if (abstract.Symbol == nullptr) { return; }
  Raise<SppAbstractTypeUseError>(ERR_ARGS(at, *unexplained(*abstract.Symbol->LinkedScope)[0]));
}

auto spp::analyse::utils::common_errors::RequireHoldableByValue(
  TypeAst const &type, Ast const &at, const StrView what, Scope const &scope, asts::meta::CompilerMetaData const &meta,
  const bool judge_substituted, TypeAst const *written) -> void {
  RequireNoDynByValue(type, at, what, scope, judge_substituted, written);
  if (meta.CurrentStage >= asts::meta::CompilerStage::kPreAnalyseSemantics) {
    RequireNotAbstractByValue(type, at, scope, judge_substituted, written);
  }
}

/// [CHECKED]
auto spp::analyse::utils::common_errors::RequireNotRefBorrow(
  scopes::TypeRef const &ref, Ast const &value, Ast const &mutator)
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
      *memory_state::StateOf(*sm.CurrentScope, sym).AstInitialization,
      "immutable symbol"));

  // Immutable borrows, even if their symbol is mutable, cannot be borrowed
  // mutably.
  RaiseIf<SppInvalidMutationError>(
    sym.MemInfo->AstBorrowed and is_conv_ref,
    ERR_ARGS(
      *sym.Name, mutator, *sym.MemInfo->AstBorrowed, "immutable borrow"));
}
