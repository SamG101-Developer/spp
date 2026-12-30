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
import spp.analyse.utils.on_demand;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.ast;
import spp.asts.cmp_statement_ast;
import spp.asts.elements_literal_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.literal_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.tuple_literal_ast;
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
use_alias(spp::asts, ElementsLiteralAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, GenericArgumentGroupAst);
use_alias(spp::asts, GenericParameterAst);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, ArrayLiteralRepeatedElementAst);
use_alias(spp::asts, LiteralAst);
use_alias(spp::asts, ObjectInitializerAst);
use_alias(spp::asts, ParenthesisedExpressionAst);
use_alias(spp::asts, TupleLiteralAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);

namespace spp::analyse::utils::comp_generics {
  /// The constants "CompTimeResolutionGuard" holds.
  static thread_local spp::Set<VariableSymbol const*> resolving_constants;

  /// Whether a value can be worked out yet ("SetCanReadValues").
  static auto can_read_values = false;

  /// What analysing a value where it is keyed needs, apart from whatever is being analysed there.
  struct KeyedAnalysis {
    Scope &At;
    ScopeManager Sm;
    CompilerMetaData Meta;

    explicit KeyedAnalysis(Scope const &scope) :
      At(const_cast<Scope&>(scope)), Sm(ScopeManager(*At.Tree()).NewManagerAt(At)) {
      Meta.CurrentStage = CompilerStage::kAnalyseSemantics;
    }
  };

  /// Off while a key is asked for what it names only ("IsOpen").
  static auto is_evaluating = true;

  /// "SettleValueType", for a value held in a slot of "slot".
  static auto SettleTypeInSlot(
    ExpressionAst &value, TypeRef const &slot, Scope const &scope) -> void;
}

auto spp::analyse::utils::comp_generics::SettleTypeInSlot(
  ExpressionAst &value, TypeRef const &slot, Scope const &scope) -> void {
  // An object says its own type, so gives each attribute's. One
  // keyed before it could be analysed ("RecordedOpaque") does not
  // know its attributes yet: analysing it types what it holds.
  if (auto const *const obj = value.To<ObjectInitializerAst>(); obj != nullptr) {
    const auto type = obj->Type.In(scope);
    if (type.Symbol == nullptr) { return; }
    const auto attrs = type_members::GetAllAttrs(*type.Symbol);
    for (auto const &arg : obj->ArgGroup->Args) {
      if (not arg->AttrIndex.has_value()) { return; }
      SettleTypeInSlot(*arg->Val, spp::get<1>(attrs[*arg->AttrIndex]), scope);
    }
    return;
  }

  // A tuple or an array has the slot's type. In a variant slot it
  // is the member of its own shape: with no one such member, it
  // stays typed by its elements.
  auto *const literal = value.To<ElementsLiteralAst>();
  if (literal == nullptr or slot.Symbol == nullptr) { return; }
  const auto elems = literal->Elements();
  const auto is_tuple = value.To<TupleLiteralAst>() != nullptr;
  const auto fits = [&](TypeRef const &type) {
    const auto same_kind = is_tuple
      ? type_predicates::IsTypeTuple(type, scope)
      : type_predicates::IsTypeArray(type, scope);
    return same_kind and type_members::IndexBoundOf(type, scope) == elems.size();
  };
  auto types = type_predicates::IsTypeVariant(slot, scope)
    ? type_members::VariantMemberRefs(slot, scope)
    : Vec<TypeRef>{slot};
  std::erase_if(types, [&](TypeRef const &type) { return not fits(type); });
  if (types.size() != 1) { return; }

  literal->SettleType(types[0].AstIn(scope));
  for (auto i = 0uz; i < elems.size(); ++i) {
    SettleTypeInSlot(*elems[i], type_members::GetNthTypeOfIndexableType(i, types[0], scope), scope);
  }
}

auto spp::analyse::utils::comp_generics::SettleValueType(
  ExpressionAst &value, VariableSymbol const &holder, Scope const &scope) -> void {
  // Most values are literals, which say their own type.
  const auto has_parts = value.To<ElementsLiteralAst>() != nullptr
    or value.To<ObjectInitializerAst>() != nullptr;
  if (has_parts) { SettleTypeInSlot(value, holder.TypeRefIn(scope), scope); }
}

auto spp::analyse::utils::comp_generics::SetCanReadValues(
  const bool can_read) -> void {
  can_read_values = can_read;
}

auto spp::analyse::utils::comp_generics::CanReadValues() -> bool {
  if (not can_read_values) { return false; }
  const auto tree = on_demand::TreeToAsk();
  return not tree.has_value() or tree->RunningParts.empty() or not tree->RunningParts.back().HoldsValues;
}

auto spp::analyse::utils::comp_generics::HoldValuesBack() -> void {
  on_demand::TreeToAsk()->RunningParts.back().HoldsValues = true;
}

auto spp::analyse::utils::comp_generics::IsPending(
  const TypeId id) -> bool {
  return id != nullptr and id->HasUnevaluated and not CanReadValues();
}

auto spp::analyse::utils::comp_generics::IsPending(
  const CompId id) -> bool {
  return id != nullptr and id->HasUnread and not CanReadValues();
}

auto spp::analyse::utils::comp_generics::IsEvaluatingKeys() -> bool {
  return is_evaluating and CanReadValues();
}

auto spp::analyse::utils::comp_generics::AnalyseKeyed(
  ObjectInitializerAst const &object, Scope const &scope) -> Unique<ObjectInitializerAst> {
  if (not CanReadValues()) { return nullptr; }
  auto with = KeyedAnalysis(scope);
  auto analysed = AstClone(&object);
  analysed->Stage7_AnalyseSemantics(with.Sm, with.Meta);
  return analysed;
}

auto spp::analyse::utils::comp_generics::IsRuntimeName(
  IdentifierAst const &name, Scope const &scope) -> bool {
  auto const *const sym = scope.FindVarSymbol(name);
  return sym != nullptr and not sym->IsCompTime();
}

auto spp::analyse::utils::comp_generics::IsOpen(
  ExpressionAst const &value, Scope const &scope) -> bool {
  // Its key says, which need not be worked out as far as its value.
  const auto _unevaluated = spp::utils::functions::ScopedAssign(is_evaluating, false);
  return not scopes::IsClosedCompId(scope.CompIdOf(value));
}

auto spp::analyse::utils::comp_generics::ConstantCompId(
  VariableSymbol const &sym, Scope const &in) -> CompId {
  // Its value as written, unless that holds a call: its type can choose the overload ("cmp x: S32 = f()"), so the
  // constant is evaluated rather than its value on its own.
  auto const &value = *sym.CompTimeValue;
  const auto has_call = type_predicates::AnyCompPart(
    value, nullptr, nullptr, [](ExpressionAst const &part) { return asts::IsFuncCall(part); });
  if (not has_call or not IsEvaluatingKeys() or CompTimeResolutionGuard::IsResolving(sym) or IsOpen(value, in)) {
    return in.CompIdOf(value);
  }
  auto with = KeyedAnalysis(in);
  EvaluateConstant(const_cast<VariableSymbol&>(sym), value, with.At, with.Sm, with.Meta);
  auto const *const result = with.Meta.CompTimeResult != nullptr ? with.Meta.CompTimeResult->To<ExpressionAst>() : nullptr;
  return in.CompIdOf(result != nullptr ? *result : value);
}

auto spp::analyse::utils::comp_generics::EvaluateKeyed(
  const CompId id, ExpressionAst const &value, Scope const &scope) -> Shared<ExpressionAst> {
  if (not IsEvaluatingKeys()) { return nullptr; }

  // Evaluating it keys it again, which is not to evaluate it.
  static auto evaluating = Set<std::remove_const_t<decltype(id)>>();
  const auto entry = spp::utils::functions::ScopedInsert(evaluating, id);
  if (not entry.Inserted()) { return nullptr; }

  auto with = KeyedAnalysis(scope);
  return EvaluateIn(*AstClone(&value), with.At, with.Sm, with.Meta, true);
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

  // The owner: a class, or an instance of a template, made now if values can be read. A type made while this constant
  // is not known is made under an identity nothing finds again.
  auto const &head = scopes::HeaderOf(owner);
  auto const *const tmpl = head.Kind == Tag::Symbol or head.Kind == Tag::Inst
    ? head.Symbol()
    : nullptr;
  auto const *const sym = head.Kind == Tag::Inst and tmpl != nullptr and tmpl->LinkedScope != nullptr
    ? TypeRef::FindOrMake(owner, *tmpl->LinkedScope).Symbol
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
  if (var->CompTimeValue == nullptr) { return member; }
  const auto value_id = ConstantCompId(*var, *decl);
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

auto spp::analyse::utils::comp_generics::CanTypeValue(
  ExpressionAst const &value, CompilerMetaData const &meta) -> bool {
  return (CanReadValues() and not meta.SkipSubstitutedConstraintChecks) or not NeedsSupScopesToType(value);
}

auto spp::analyse::utils::comp_generics::ExpectedCompTypeOf(
  GenericParameterAst const &param, Scope const &params_scope) -> Shared<TypeRef> {
  // A parameter typed by another one ("cmp n: T") has no type to
  // give until that one is bound, and a pack's is its elements'.
  if (param.IsVariadic() or param.IsTypeParam()) { return nullptr; }

  // Read once per scope and written type: every argument naming the parameter there is analysed against the same.
  auto &read = param.CompTypeReadCache;
  if (read.In != &params_scope or read.Of != param.CompType.Get().get()) {
    read = {&params_scope, param.CompType.Get().get(), nullptr};
    if (type_predicates::IsTypeConcrete(*param.CompType.Get(), params_scope)) {
      read.Ref = MakeShared<TypeRef>(param.CompType.In(params_scope));
    }
  }
  return read.Ref;
}

auto spp::analyse::utils::comp_generics::ExpectCompParamTypes(
  GenericArgumentGroupAst const &args, GenericParameterGroupAst const &params, Scope const &params_scope) -> void {
  auto const &all_args = args.Args;
  const auto bound = type_resolution::ParamsBoundByArgs(all_args, params.Params);
  for (auto i = 0uz; i < all_args.size(); ++i) {
    if (not all_args[i]->IsCompArg() or bound[i] == nullptr) { continue; }
    if (auto type = ExpectedCompTypeOf(*bound[i], params_scope); type != nullptr) {
      all_args[i]->ExpectedCompType = std::move(type);
    }
  }
}

auto spp::analyse::utils::comp_generics::MemberCompId(
  const TypeId owner, const spp::utils::InternedId name, Opt<Scope const&> declared_in) -> CompId {
  if (scopes::IsClosedTypeId(owner)) {
    const auto read = FindCompMemberId(owner, name, declared_in);
    if (scopes::IsValueCompId(read)) { return read; }

    // Not a value yet: its block is not attached, or it is set from a call.
    if (not CanReadValues()) {
      return scopes::InternCompKey(CompKey::OfMember(scopes::TypeIdWord(owner), name, true));
    }
    if (read != nullptr) { return read; }
  }
  return scopes::InternCompKey(CompKey::OfMember(scopes::TypeIdWord(owner), name));
}

auto spp::analyse::utils::comp_generics::FoldCompCall(
  ExpressionAst &value, ScopeManager &sm, CompilerMetaData &meta) -> Unique<ExpressionAst> {
  IMPORT_UTILS;
  // One naming a parameter still open is left for each instantiation, and one with no call or operation in it is a value
  // already, kept as written for errors to point at. One that does not fold is evaluated for the error it raises.
  const auto is_worked_out = [](ExpressionAst const &part) {
    return part.To<ArrayLiteralRepeatedElementAst>() != nullptr or (part.To<LiteralAst>() == nullptr
      and part.To<IdentifierAst>() == nullptr and part.To<ObjectInitializerAst>() == nullptr);
  };
  if (not IsEvaluatingKeys() or not type_predicates::AnyCompPart(value, nullptr, nullptr, is_worked_out)) {
    return nullptr;
  }
  const auto id = sm.CurrentScope->CompIdOf(value);
  if (not scopes::IsConcreteCompId(id)) { return nullptr; }
  if (scopes::IsValueCompId(id)) { return sm.CurrentScope->CompAstOf(id); }
  if (not id->HasUnread and not id->Any([](CompKey const &part) { return part.Kind == CompKey::Part::Op; })) {
    return nullptr;
  }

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
  auto *const facts = sym.Stmt != nullptr ? sym.Stmt->Facts() : nullptr;
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, facts != nullptr ? facts : meta.Facts);
  sym.OwnCompTimeValue()->EvaluateCompTime(tm, meta);
}

/// [CHECKED]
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
