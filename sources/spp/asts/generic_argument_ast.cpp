module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.generic_argument_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.expr_parts;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.type_resolution;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.binary_expression_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.convention_ast;
import spp.asts.elements_literal_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.literal_ast;
import spp.asts.object_initializer_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.asts.utils.comp_value;
import spp.lex.tokens;
import spp.utils.functions;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
auto spp::asts::GenericArgumentAst::NewType(
  Shared<TypeAst> name, decltype(TypeVal) val) -> Unique<GenericArgumentAst> {
  // Build a new generic argument for a type argument.
  return MakeUnique<GenericArgumentAst>(std::move(name), std::move(val), nullptr);
}

auto spp::asts::GenericArgumentAst::NewComp(
  Shared<TypeAst> name, Shared<ExpressionAst> val) -> Unique<GenericArgumentAst> {
  // Build a new generic argument for a comp argument.
  return MakeUnique<GenericArgumentAst>(std::move(name), nullptr, std::move(val));
}

spp::asts::GenericArgumentAst::GenericArgumentAst(
  Shared<TypeAst> name,
  decltype(TypeVal) type_val,
  Shared<ExpressionAst> comp_val) :
  OrderableAst(name != nullptr ? utils::OrderableTag::kKeywordArg : utils::OrderableTag::kPositionalArg),
  TypeVal(std::move(type_val)),
  CompVal(std::move(comp_val)),
  _KeywordName(std::move(name)) {
}

spp::asts::GenericArgumentAst::~GenericArgumentAst() = default;

auto spp::asts::GenericArgumentAst::PosStart() const -> std::size_t {
  // Use the name, or the value for a positional argument.
  return _KeywordName != nullptr ? _KeywordName->PosStart() : Value()->PosStart();
}

auto spp::asts::GenericArgumentAst::PosEnd() const -> std::size_t {
  // Use the value.
  return Value()->PosEnd();
}

auto spp::asts::GenericArgumentAst::Clone() const -> Unique<Ast> {
  // Not the type a comp value is analysed against: one analysed is held or
  // typed already, and naming the copy's arguments gives it again.
  auto ast = MakeUnique<GenericArgumentAst>(
    AstCloneShared(_KeywordName), AstCloneShared(TypeVal), CompVal.Written);
  ast->CompVal = CompVal.Clone();
  return ast;
}

auto spp::asts::GenericArgumentAst::ToString() const -> Str {
  SPP_STRING_START;
  if (_KeywordName != nullptr) {
    SPP_STRING_APPEND(_KeywordName);
    SPP_STRING_APPEND_RAW("=");
  }
  if (IsTypeArg()) { SPP_STRING_APPEND(TypeVal); }
  else { SPP_STRING_APPEND(CompVal.Get()); }
  SPP_STRING_END;
}

auto spp::asts::GenericArgumentAst::operator==(
  GenericArgumentAst const &other) const -> bool {
  // Equal when given the same way (keyword or positional),
  // under the same name, with values of the same kind that
  // are equal.
  if ((_KeywordName == nullptr) != (other._KeywordName == nullptr)) { return false; }
  if (_KeywordName != nullptr and *_KeywordName != *other._KeywordName) { return false; }
  if (IsTypeArg() and other.IsTypeArg()) { return *TypeVal == *other.TypeVal; }
  return IsCompArg() and other.IsCompArg() and *CompVal.Get() == *other.CompVal.Get();
}

auto spp::asts::GenericArgumentAst::IsTypeArg() const -> bool {
  return TypeVal != nullptr;
}

auto spp::asts::GenericArgumentAst::IsCompArg() const -> bool {
  return CompVal.Written != nullptr;
}

auto spp::asts::GenericArgumentAst::KeywordName() const -> Shared<TypeAst> const& {
  return _KeywordName;
}

auto spp::asts::GenericArgumentAst::Value() const -> ExpressionAst* {
  return IsTypeArg() ? TypeVal.get() : CompVal.Get().get();
}

auto spp::asts::GenericArgumentAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Analysed by its kind of value.
  if (IsTypeArg()) { AnalyseTypeVal(sm, meta); }
  else { AnalyseCompVal(sm, meta); }
}

auto spp::asts::GenericArgumentAst::AnalyseTypeVal(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // "Self" in a declaration's head is kept, for the caller
  // to decide per use, as it is in a type's own scope (a
  // class's, or a generic parameter's); in an expression (or
  // a constant's value) it is the enclosing type.
  if (TypeVal->IsSelfType()) {
    auto const *const node = sm.CurrentScope->AstNode;
    const auto in_expr = sm.CurrentScope->LinkedTypeSymbol == nullptr and (node == nullptr
      or AstAs<ExpressionAst>(node) != nullptr
      or AstAs<CmpStatementAst>(node) != nullptr);
    if (not in_expr) { return; }
    TypeVal = TypeAst::WithSourceSpanOf(sm.CurrentScope->FindEnclosingSelfType(), *TypeVal);
  }
  TypeVal->Analyse(sm, meta);
  auto const &scope = *sm.CurrentScope;

  // An argument keeps its own node, recording what it names
  // here ("type_resolution::StampType"), so it is read by
  // identity rather than by spelling. One naming a generic
  // is not rewritten to a binding's value: that would re-bind
  // it with an instantiation's own parameters ("Single[Arr[T]]"
  // written inside "Single" never ends).
  // Already stamped by its own analysis, mostly ("StampType" keeps the first).
  if (TypeVal->StampedTypeId() != nullptr) { return; }
  if (auto const *const val_sym = scope.FindTypeSymbol(FromPtr(TypeVal.get())); val_sym != nullptr) {
    type_resolution::StampType(*TypeVal, *val_sym);
  }
}

auto spp::asts::GenericArgumentAst::AnalyseCompVal(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // A comp expression ("n + 1") resolves its operator through
  // the sup scopes of its operand's type, so it waits until
  // they can be read; a literal or a name needs no sup scope.
  if (not comp_generics::CanTypeValue(*CompVal.Get(), meta)) { return; }

  // Analysed where it is: it still reads as written after, which
  // is what is folded, keyed and substituted.
  AnalyseCompValInPlace(sm, meta);
  auto &target = *CompVal.Get();
  common_errors::RequirePrimary(target, sm);

  // Stamp every comp parameter named here - nested ones too
  // ("n + 1") - with that parameter, so a copy of this argument
  // carried into another scope keeps naming it there, where the
  // same spelling may name another.
  type_resolution::StampCompParts(*CompVal.Get(), *sm.CurrentScope);
}

auto spp::asts::GenericArgumentAst::AnalyseCompValInPlace(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // A runtime name has no value to be an argument, wherever it is
  // in one ("x", "(1, x)", "Foo(a=x)", "o.a").
  ignore = expr_parts::AnyCompPart(*CompVal.Get(), [&sm](IdentifierAst const &name) {
    RaiseIf<SppCompTimeConstantError>(comp_generics::IsRuntimeName(name, *sm.CurrentScope), ERR_ARGS(name));
    return false;
  });

  // One that folds to a value ("1 + 2", "ct()") is that value from
  // here on ("Scope::FoldedCompAstOf"), checked against its type's
  // bounds, and is not analysed. An array, a tuple or an object is
  // analysed whatever it folds to: each part has a type to meet.
  const auto value = Unparenthesised(*CompVal.Get());
  const auto has_parts = value->To<ElementsLiteralAst>() != nullptr
    or value->To<ObjectInitializerAst>() != nullptr;
  const auto needs_sups = analyse::utils::comp_generics::NeedsSupScopesToType(*CompVal.Get());
  const auto settle_folded = [&] {
    auto folded = sm.CurrentScope->FoldedCompAstOf(*CompVal.Get());
    if (folded == nullptr) { return false; }
    if (auto const *const lit = folded->To<IntegerLiteralAst>(); lit != nullptr) {
      lit->ValidateBounds(*CompVal.Get());
    }
    CompVal.Settle(std::move(folded));
    return true;
  };
  if (not has_parts and needs_sups and settle_folded()) { return; }

  // A comp argument is an expression of its own: nothing the
  // enclosing one set up - the return type a "ret" resolves
  // overloads against, an assignment target - applies to it. Its
  // target is its parameter's type, where that is known: without
  // it, a variant array ("[Some(val=1), None]") would hold each
  // element to the first one's type. A comp pack named alone is
  // forwarded as its list ("A[ns]", as "Tup[Ts]" is for a type
  // pack); one inside an expression is no value there.
  const auto _meta_guard = MetaGuard(meta);
  meta.ReturnTypeOverloadResolverType = nullptr;
  meta.ClearAssignmentTarget();
  meta.AllowPackWhole = CompVal.Get()->To<IdentifierAst>() != nullptr;
  if (ExpectedCompType != nullptr) { meta.AssignmentTargetType = ExpectedCompType->ViewIn(*sm.CurrentScope); }
  if (not needs_sups) {
    CompVal.Get()->Analyse(sm, meta);
    return;
  }

  // Held as analysed, with facts of its own, so analysing it again does
  // nothing more, in whichever body the type naming it is read.
  auto facts = MakeShared<body_facts::BodyFacts>();
  {
    const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, facts.get());
    CompVal.Get()->Analyse(sm, meta);

    // A call being worked out already is not folded above: choosing
    // the overload of "f(1)" reads a type naming "f(1)" ("fun f() ->
    // A[f(1)]"). It is chosen by now, so is evaluated here.
    const auto id = sm.CurrentScope->CompIdOf(*CompVal.Get());
    if (not has_parts and comp_generics::IsEvaluatingKeys()
      and id->HasUnread and analyse::scopes::IsConcreteCompId(id)) {
      auto result = comp_generics::EvaluateIn(*CompVal.Get(), *sm.CurrentScope, sm, meta);
      RaiseIf<SppCompTimeConstantError>(result == nullptr, ERR_ARGS(*CompVal.Get()));
      CompVal.Settle(std::move(result));
      return;
    }
  }
  CompVal.ShareFrom(*sm.CurrentScope, std::move(facts));

  // One of literals alone is a value already, kept as written for
  // errors to point at.
  const auto is_worked_out = [](ExpressionAst const &part) {
    return part.To<ArrayLiteralRepeatedElementAst>() != nullptr or (part.To<LiteralAst>() == nullptr
      and part.To<IdentifierAst>() == nullptr and part.To<ObjectInitializerAst>() == nullptr);
  };
  if (has_parts and comp_generics::IsEvaluatingKeys()
    and expr_parts::AnyCompPart(*CompVal.Get(), nullptr, nullptr, is_worked_out)) { settle_folded(); }
}

SPP_MOD_END
