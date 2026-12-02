module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.comp_generics;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.ast;
import spp.asts.binary_expression_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.literal_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.token_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_size;
import spp.lex.lexer;
import spp.parse.parser_spp;
import spp.utils.functions;
import spp.utils.interner;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, CompKey);
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeKey);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, BinaryExpressionAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, GenericArgumentGroupAst);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, ArrayLiteralRepeatedElementAst);
use_alias(spp::asts, LiteralAst);
use_alias(spp::asts, ParenthesisedExpressionAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::comp_generics {
  /// The constants "CompTimeResolutionGuard" holds.
  static thread_local spp::Set<VariableSymbol const*> resolving_constants;
}

auto spp::analyse::utils::comp_generics::FindCompMemberId(
  const TypeId owner, const StrView name, Scope const *const declared_in) -> CompId {
  // Convert the type-interned owner into a comp key, and intern
  // the comp key into the cache.
  using Tag = TypeKey::Tag;
  const auto member = InternCompKey(CompKey::OfMember(TypeIdWord(owner), name));

  // Constants defined through each other ("cmp a = Self::b",
  // "cmp b = Self::a") stay members: a constant asked for
  // again while it is being read is its member identity.
  thread_local auto reading = Set<std::remove_const_t<decltype(member)>>();
  const auto entry = spp::utils::functions::ScopedInsert(reading, member);
  if (not entry.Inserted()) { return member; }

  // The owner: a class, or a made instance of a template.
  auto const &head = scopes::HeaderOf(owner);
  auto const *const tmpl = head.Kind == Tag::Symbol or head.Kind == Tag::Inst
    ? head.Symbol()
    : nullptr;
  auto const *const sym = head.Kind == Tag::Inst and tmpl != nullptr and tmpl->LinkedScope != nullptr
    ? tmpl->LinkedScope->FindTypeSymbolById(owner)
    : tmpl;
  if (sym == nullptr or sym->LinkedScope == nullptr) { return nullptr; }

  // The constant, where the owner's blocks declare it; while those are being attached, where its template's do (the
  // same constant: a value naming the instance's parameters stays a member below); before then, where the block a
  // "Self::n" is written in declares it ("declared_in", the block "Self" names).
  const auto id = MakeShared<IdentifierAst>(0uz, Str(name));
  auto const *var = static_cast<VariableSymbol const*>(nullptr);
  auto const *decl = static_cast<Scope const*>(nullptr);
  for (auto const &found : member_lookup::ScopesDeclaringVar(*sym->LinkedScope, *id)) {
    var = found.Symbol;
    decl = found.Where;
    break;
  }
  if (var == nullptr) {
    auto *const base = TypeRef::ForKindCheck(*sym, *sym->LinkedScope).Template();
    for (auto const *block : sym->LinkedScope->Tree()->SupBlocksOf(base)) {
      if (auto const *const found = block->FindVarSymbol(id.get(), true); found != nullptr) {
        var = found;
        decl = block;
        break;
      }
    }
  }
  if (var == nullptr and declared_in != nullptr) {
    if (auto const *const found = declared_in->FindVarSymbol(id.get(), true);
      found != nullptr and found->CompTimeValue != nullptr) {
      var = found;
      decl = declared_in;
    }
  }
  if (var == nullptr or decl == nullptr) { return nullptr; }

  // Its value's identity, where it is declared, when that is a value all the way down ("scopes::IsValueCompId"); one
  // still naming a parameter or a constant, holding anything opaque, or not folding, keeps the member as its identity.
  auto const *const value = var->CompTimeValue != nullptr ? var->CompTimeValue->To<ExpressionAst>() : nullptr;
  if (value == nullptr) { return member; }
  const auto value_id = decl->CompIdOf(*value);
  return scopes::IsValueCompId(value_id) ? value_id : member;
}

/// [CHECKED]
auto spp::analyse::utils::comp_generics::NeedsSupScopesToType(
  ExpressionAst const &value) -> bool {
  // Asked of the value itself first: anything but a bare literal
  // or name answers at once, so an operand is never reached. A
  // repeated array is a literal, but checks its element is "Copy"
  // through the element type's "sup" scopes.
  return type_predicates::AnyCompPart(value, nullptr, nullptr, [](ExpressionAst const &part) {
    if (part.To<ArrayLiteralRepeatedElementAst>() != nullptr) { return true; }
    return part.To<LiteralAst>() == nullptr and part.To<IdentifierAst>() == nullptr;
  });
}

auto spp::analyse::utils::comp_generics::ExpectCompParamTypes(
  GenericArgumentGroupAst const &args, GenericParameterGroupAst const &params, Scope const &params_scope) -> void {
  // A parameter typed by another one ("cmp n: T") has no type to
  // give until that one is bound, and a pack's is its elements'.
  auto const &all_args = args.Args;
  const auto bound = type_resolution::ParamsBoundByArgs(all_args, params.Params);
  for (auto i = 0uz; i < all_args.size(); ++i) {
    auto const *const param = bound[i];
    if (not all_args[i]->IsCompArg() or param == nullptr or param->IsVariadic() or param->CompType == nullptr) {
      continue;
    }

    // Read once per scope and written type: every argument naming the parameter there is analysed against the same.
    auto &read = param->CompTypeReadCache;
    if (read.In != &params_scope or read.Of != param->CompType.get()) {
      read = {&params_scope, param->CompType.get(), nullptr};
      if (type_predicates::IsTypeConcrete(*param->CompType, params_scope)) {
        read.Ref = MakeShared<TypeRef>(TypeRef::Of(*param->CompType, params_scope));
      }
    }
    if (read.Ref != nullptr) { all_args[i]->ExpectedCompType = read.Ref; }
  }
}

auto spp::analyse::utils::comp_generics::FoldCompCall(
  ExpressionAst &value, ScopeManager *sm, CompilerMetaData *meta) -> Unique<ExpressionAst> {
  IMPORT_UTILS;
  const auto has_call = type_predicates::AnyCompPart(value, nullptr, nullptr, [](ExpressionAst const &part) {
    return asts::IsFuncCall(&part);
  });
  const auto unfolded_op = [&] {
    if (not IsCompOperator(value)) { return false; }
    const auto id = sm->CurrentScope->CompIdOf(value);
    return scopes::IsClosedCompId(id) and not scopes::IsValueCompId(id);
  };
  if ((not has_call and not unfolded_op()) or sm->CurrentScope->IsInTemplate()) { return nullptr; }

  // Folded with its own walk over the scope it is written in, as a "cmp" statement's value and an array literal's
  // repeat count are; what the walk sets is put back, but the result, which is carried out.
  auto tm = sm->NewManagerAt(sm->CurrentScope);
  {
    const auto _meta_guard = asts::meta::MetaGuard(meta);
    meta->CompTimeResult = nullptr;
    value.EvaluateCompTime(&tm, meta);
  }
  RaiseIf<SppCompTimeConstantError>(meta->CompTimeResult == nullptr, ERR_ARGS(value));
  return std::move(meta->CompTimeResult);
}

/// [CHECKED]
auto spp::analyse::utils::comp_generics::IsCompOperator(
  ExpressionAst const &value) -> bool {
  // A comp expression is an operator if any part is a binary
  // operation ast of a parenthesized expression.
  return type_predicates::AnyCompPart(value, nullptr, nullptr, [](ExpressionAst const &part) {
    return part.To<BinaryExpressionAst>() != nullptr or part.To<ParenthesisedExpressionAst>() != nullptr;
  });
}

SPP_MOD_BEGIN
spp::analyse::utils::comp_generics::CompTimeResolutionGuard::CompTimeResolutionGuard(
  VariableSymbol const *const sym) :
  _Entry(resolving_constants, sym) {
}

auto spp::analyse::utils::comp_generics::CompTimeResolutionGuard::IsResolving(
  VariableSymbol const *const sym) -> bool {
  return resolving_constants.contains(sym);
}

SPP_MOD_END
