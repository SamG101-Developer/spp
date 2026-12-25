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
import spp.analyse.utils.comp_constraints;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.ast;
import spp.asts.cmp_statement_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.literal_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.type_ast;
import spp.asts.unary_expression_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.functions;
import spp.utils.interner;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, CompKey);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeKey);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, GenericArgumentGroupAst);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, ArrayLiteralRepeatedElementAst);
use_alias(spp::asts, LiteralAst);
use_alias(spp::asts, ParenthesisedExpressionAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::comp_generics {
  /// The constants "CompTimeResolutionGuard" holds.
  static thread_local spp::Set<VariableSymbol const*> resolving_constants;

  /// Whether "value" names a generic parameter with no value where it is
  /// read ("scope"), its calls' own generic arguments included ("own[k]()").
  /// The scope alone does not say: an instance made for a call inside a
  /// template binds its parameters to that template's.
  static auto NamesOpenGn(ExpressionAst const &value, Scope const &scope) -> bool;
}

auto spp::analyse::utils::comp_generics::NamesOpenGn(
  ExpressionAst const &value, Scope const &scope) -> bool {
  const auto open_type = [&](asts::TypeAst const &type) {
    const auto id = scope.TypeIdOf(type);
    return id != nullptr and scopes::DoesTypeIdNameAnyGnParams(id);
  };
  const auto open_call = [&](ExpressionAst const &part) {
    auto const *const postfix = part.To<asts::PostfixExpressionAst>();
    auto const *const call = postfix != nullptr
      ? postfix->Op->To<asts::PostfixExpressionOperatorFunctionCallAst>()
      : nullptr;
    return call != nullptr and genex::any_of(call->GnArgGroup->Args, [&](auto const &arg) {
      return arg->IsCompArg() ? NamesOpenGn(*arg->CompVal.Get(), scope) : open_type(*arg->TypeVal);
    });
  };
  return not comp_constraints::GnCompParamsNamedBy(value, scope).empty()
    or type_predicates::AnyCompPart(value, nullptr, open_type, open_call);
}

auto spp::analyse::utils::comp_generics::FindCompMemberId(
  const TypeId owner, const spp::utils::InternedId name, Opt<Scope const&> declared_in) -> CompId {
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
  const auto id = Shared<IdentifierAst>(IdentifierAst::OfNameId(name));
  const auto declaring = member_lookup::ScopesDeclaringVar(*sym->LinkedScope, *id);
  auto const *var = declaring.empty() ? nullptr : static_cast<VariableSymbol const*>(declaring.front().Symbol);
  auto const *decl = declaring.empty() ? nullptr : static_cast<Scope const*>(declaring.front().Where);
  if (var == nullptr) {
    auto *const base = TypeRef::ForKindCheck(*sym, *sym->LinkedScope).Template();
    for (auto const *block : sym->LinkedScope->Tree()->SupBlocksOf(*base)) {
      if (auto const *const found = block->FindVarSymbol(FromPtr(id.get()), true); found != nullptr) {
        var = found;
        decl = block;
        break;
      }
    }
  }
  if (var == nullptr and declared_in.has_value()) {
    if (auto const *const found = declared_in->FindVarSymbol(FromPtr(id.get()), true);
      found != nullptr and found->CompTimeValue != nullptr) {
      var = found;
      decl = ToPtr(declared_in);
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
    if (not all_args[i]->IsCompArg() or param == nullptr or param->IsVariadic() or param->IsTypeParam()) {
      continue;
    }

    // Read once per scope and written type: every argument naming the parameter there is analysed against the same.
    auto &read = param->CompTypeReadCache;
    if (read.In != &params_scope or read.Of != param->CompType.Get().get()) {
      read = {&params_scope, param->CompType.Get().get(), nullptr};
      if (type_predicates::IsTypeConcrete(*param->CompType.Get(), params_scope)) {
        read.Ref = MakeShared<TypeRef>(param->CompType.In(params_scope));
      }
    }
    if (read.Ref != nullptr) { all_args[i]->ExpectedCompType = read.Ref; }
  }
}

auto spp::analyse::utils::comp_generics::MemberCompId(
  const TypeId owner, const spp::utils::InternedId name, Opt<Scope const&> declared_in) -> CompId {
  if (scopes::IsClosedTypeId(owner)) {
    if (const auto read = FindCompMemberId(owner, name, declared_in); read != nullptr) { return read; }
  }
  return scopes::InternCompKey(CompKey::OfMember(scopes::TypeIdWord(owner), name));
}

auto spp::analyse::utils::comp_generics::FoldCompCall(
  ExpressionAst &value, ScopeManager &sm, CompilerMetaData &meta) -> Unique<ExpressionAst> {
  IMPORT_UTILS;
  // A unary operator ("~n") is the call it maps to ("n.bit_not()").
  const auto has_call = type_predicates::AnyCompPart(value, nullptr, nullptr, [](ExpressionAst const &part) {
    return asts::IsFuncCall(part) or part.To<asts::UnaryExpressionAst>() != nullptr;
  });
  const auto unfolded_op = [&] {
    if (not IsCompOperator(value)) { return false; }
    const auto id = sm.CurrentScope->CompIdOf(value);
    return scopes::IsClosedCompId(id) and not scopes::IsValueCompId(id);
  };
  if ((not has_call and not unfolded_op()) or sm.CurrentScope->IsInTemplate()) { return nullptr; }
  if (NamesOpenGn(value, *sm.CurrentScope)) { return nullptr; }

  // Folded where it is written.
  auto folded = EvaluateIn(value, *sm.CurrentScope, sm, meta);
  RaiseIf<SppCompTimeConstantError>(folded == nullptr, ERR_ARGS(value));
  return folded;
}

auto spp::analyse::utils::comp_generics::EvaluateIn(
  ExpressionAst &value, Opt<Scope&> scope, ScopeManager &sm, CompilerMetaData &meta, const bool analyse)
  -> Unique<ExpressionAst> {
  auto tm = sm.NewManagerAt(scope);
  {
    const auto _meta_guard = asts::meta::MetaGuard(meta);
    meta.CompTimeResult = nullptr;
    if (analyse) { value.Stage7_AnalyseSemantics(tm, meta); }
    value.EvaluateCompTime(tm, meta);
  }
  return std::move(meta.CompTimeResult);
}

auto spp::analyse::utils::comp_generics::EvaluateConstant(
  VariableSymbol &sym, asts::Ast const &at, Opt<Scope&> in, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  if (sym.Stmt != nullptr) { sym.Stmt->AnalyseAhead(at, sm, meta); }
  RaiseIf<SppCompTimeConstantError>(
    sym.CompTimeValue == nullptr or CompTimeResolutionGuard::IsResolving(sym), ERR_ARGS(at));
  const auto _guard = CompTimeResolutionGuard(sym);
  auto tm = sm.NewManagerAt(in);
  sym.OwnCompTimeValue()->EvaluateCompTime(tm, meta);
}

/// [CHECKED]
auto spp::analyse::utils::comp_generics::IsCompOperator(
  ExpressionAst const &value) -> bool {
  // A comp expression is an operator if any part is a binary
  // operation ast of a parenthesized expression.
  return type_predicates::AnyCompPart(value, nullptr, nullptr, [](ExpressionAst const &part) {
    return operator_desugaring::OperationOf(part).has_value() or part.To<ParenthesisedExpressionAst>() != nullptr;
  });
}

SPP_MOD_BEGIN
spp::analyse::utils::comp_generics::CompTimeResolutionGuard::CompTimeResolutionGuard(
  VariableSymbol const &sym) :
  _Entry(resolving_constants, &sym) {
}

auto spp::analyse::utils::comp_generics::CompTimeResolutionGuard::IsResolving(
  VariableSymbol const &sym) -> bool {
  return resolving_constants.contains(&sym);
}

SPP_MOD_END
