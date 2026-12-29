module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.generic_parameter_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.comp_constraints;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.packs;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.annotation_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.generic_parameter_type_constraints_ast;
import spp.asts.identifier_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.ast_utils;
import spp.asts.utils.orderable;
import spp.asts.utils.visibility;
import spp.lex.tokens;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompConstraintAtom);
use_alias(spp::analyse::scopes, NameTypeIdOf);
use_alias(spp::analyse::scopes, NextGnParamId);
use_alias(spp::analyse::scopes, ParamCompId);
use_alias(spp::analyse::scopes, RegisterGnCompParam);
use_alias(spp::analyse::scopes, RegisterGnTypeParam);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeKind);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// The atoms of a comp constraint: its parts between top-level
  /// "and"s, through parentheses ("(a and b) and c" is three).
  static auto AtomsOf(
    ExpressionAst const &expr, Vec<ExpressionAst const*> &out) -> void;

  /// The first part of a comp constraint that is no compile-time
  /// value: a name of a runtime one (anything but a comp generic, a
  /// "cmp" constant or a function), or a call of a function that is
  /// not "cmp". Null when every part is one.
  static auto FindRuntimePart(
    ExpressionAst const &expr, Scope const &scope, CompilerMetaData const &meta) -> Ast const*;

  /// Link each "type" alias a default names, as its target can leave out an
  /// argument that this default is needed for. One being linked now is what
  /// asked for the default, so needs itself (E3).
  static auto LinkAliasesIn(
    TypeAst const &type, ScopeManager const &sm, CompilerMetaData const &meta) -> void;
}

auto spp::asts::LinkAliasesIn(
  TypeAst const &type, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  IMPORT_UTILS;

  // Looked up whole, so a namespace before the name is where it is found.
  auto const *const sym = sm.CurrentScope->FindHeadSymbol(type);
  if (sym != nullptr and sym->Alias != nullptr and sym->Alias->Stmt != nullptr and not sym->Alias->IsFromUseStmt) {
    RaiseIf<SppCompTimeConstantError>(sym->Alias->Stmt->IsLinking(), ERR_ARGS(type, Vec<Ast const*>()));
    sym->Alias->Stmt->AskTarget(*sym, type, sm, meta);
  }
  auto const *const part = type.LastTypePart();
  if (part == nullptr) { return; }
  for (auto const &arg : part->GnArgGroup->Args) {
    if (arg->IsTypeArg()) { LinkAliasesIn(*arg->TypeVal, sm, meta); }
  }
}

auto spp::asts::AtomsOf(
  ExpressionAst const &expr, Vec<ExpressionAst const*> &out) -> void {
  if (const auto paren = expr.To<ParenthesisedExpressionAst>(); paren != nullptr) {
    AtomsOf(*paren->Expr, out);
    return;
  }
  if (const auto op = analyse::utils::operator_desugaring::OperationOf(expr);
    op.has_value() and op->Op == lex::SppTokenType::KW_AND) {
    AtomsOf(op->Lhs, out);
    AtomsOf(op->Rhs, out);
    return;
  }
  out.emplace_back(&expr);
}

auto spp::asts::FindRuntimePart(
  ExpressionAst const &expr, Scope const &scope, CompilerMetaData const &meta) -> Ast const* {
  auto found = static_cast<Ast const*>(nullptr);
  const auto runtime_name = [&](IdentifierAst const &name) {
    if (analyse::utils::comp_generics::IsRuntimeName(name, scope)) { found = &name; }
    return found != nullptr;
  };
  const auto runtime_call = [&](ExpressionAst const &part) {
    if (not IsFuncCall(part)) { return false; }
    auto const *const call = part.As<PostfixExpressionAst>()->Op->As<PostfixExpressionOperatorFunctionCallAst>();
    auto const *const proto = call->ResolvedProto(meta);
    if (proto != nullptr and proto->Template()->TokCmp == nullptr) { found = &part; }

    // The walk reads a call's arguments as written, which hold no
    // results: what it passes is asked here ("id(rt())").
    for (auto const &arg : call->Passed(meta).Args) {
      if (found == nullptr) { found = FindRuntimePart(*arg->Val, scope, meta); }
    }
    return found != nullptr;
  };
  ignore = analyse::utils::type_predicates::AnyCompPart(expr, runtime_name, nullptr, runtime_call);
  return found;
}

SPP_MOD_BEGIN
spp::asts::GenericParameterAst::GenericParameterAst(
  decltype(TokCmp) &&tok_cmp,
  decltype(TokEllipsis) &&tok_ellipsis,
  decltype(Name) name,
  decltype(TypeConstraints) &&constraints,
  decltype(TokColon) &&tok_colon,
  Shared<TypeAst> comp_type,
  decltype(TokAnd) &&tok_and,
  decltype(CompConstraint) comp_constraint,
  decltype(TokAssign) &&tok_assign,
  decltype(TypeDefault) type_default,
  decltype(CompDefault) comp_default) :
  OrderableAst(
    tok_ellipsis != nullptr
    ? utils::OrderableTag::kVariadicParam
    : type_default != nullptr or comp_default != nullptr
    ? utils::OrderableTag::kOptionalParam
    : utils::OrderableTag::kRequiredParam),
  TokCmp(std::move(tok_cmp)),
  TokEllipsis(std::move(tok_ellipsis)),
  Name(std::move(name)),
  TypeConstraints(std::move(constraints)),
  TokColon(std::move(tok_colon)),
  CompType(std::move(comp_type)),
  TokAnd(std::move(tok_and)),
  CompConstraint(std::move(comp_constraint)),
  TokAssign(std::move(tok_assign)),
  TypeDefault(std::move(type_default)),
  CompDefault(std::move(comp_default)),
  _CompConstraints(MakeShared<Vec<CompConstraintAtom>>()) {
  // Default the tokens and constraints of the parameter's kind.
  using lex::SppTokenType;
  if (IsCompParam()) {
    SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokCmp, SppTokenType::KW_CMP, "cmp");
    SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokColon, SppTokenType::TK_COLON, ":");
    if (CompConstraint != nullptr) {
      SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokAnd, SppTokenType::KW_AND, "and");
    }
  }
  else {
    SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TypeConstraints);
  }
  if (IsOptional()) {
    SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokAssign, SppTokenType::TK_ASSIGN, "=");
  }
}

spp::asts::GenericParameterAst::~GenericParameterAst() = default;

auto spp::asts::GenericParameterAst::IsTypeParam() const -> bool {
  return CompType.Written == nullptr;
}

auto spp::asts::GenericParameterAst::IsCompParam() const -> bool {
  return CompType.Written != nullptr;
}

auto spp::asts::GenericParameterAst::IsVariadic() const -> bool {
  return TokEllipsis != nullptr;
}

auto spp::asts::GenericParameterAst::IsOptional() const -> bool {
  return TypeDefault != nullptr or CompDefault != nullptr;
}

auto spp::asts::GenericParameterAst::PosStart() const -> std::size_t {
  // Use the first token: "cmp", "..", or the name.
  if (TokCmp != nullptr) { return TokCmp->PosStart(); }
  if (IsVariadic()) { return TokEllipsis->PosStart(); }
  return Name->PosStart();
}

auto spp::asts::GenericParameterAst::PosEnd() const -> std::size_t {
  // Use the default, then a comp parameter's constraint, then
  // its type, then the ".." of a variadic type parameter, then
  // the name.
  if (TypeDefault != nullptr) { return TypeDefault->PosEnd(); }
  if (CompDefault != nullptr) { return CompDefault->PosEnd(); }
  if (CompConstraint != nullptr) { return CompConstraint->PosEnd(); }
  if (IsCompParam()) { return CompType.Written->PosEnd(); }
  if (IsVariadic()) { return TokEllipsis->PosEnd(); }
  return Name->PosEnd();
}

auto spp::asts::GenericParameterAst::GetCompConstraints() const -> Vec<CompConstraintAtom> const& {
  return *_CompConstraints;
}

auto spp::asts::GenericParameterAst::ShareParamId(
  GenericParameterAst const &that) -> void {
  _ParamId = that._ParamId;
  _CompConstraints = that._CompConstraints;
}

auto spp::asts::GenericParameterAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<GenericParameterAst>(
    AstClone(TokCmp),
    AstClone(TokEllipsis),
    AstCloneShared(Name),
    AstClone(TypeConstraints),
    AstClone(TokColon),
    CompType.Written,
    AstClone(TokAnd),
    CompConstraint,
    AstClone(TokAssign),
    AstCloneShared(TypeDefault),
    CompDefault);
  ast->CompType = CompType.Clone();
  ast->IsInherited = IsInherited;
  ast->_ParamId = _ParamId;
  ast->_CompConstraints = _CompConstraints;

  // What is resolved is resolved in the copy, and the rest is still to be,
  // where the names were written.
  ast->_Scope = _Scope;
  if (_DefaultPart.IsDone()) { ast->_DefaultPart = _DefaultPart; }
  if (_HeaderPart.IsDone()) { ast->_HeaderPart = _HeaderPart; }
  return ast;
}

auto spp::asts::GenericParameterAst::ToString() const -> Str {
  SPP_STRING_START;
  if (IsCompParam()) {
    SPP_STRING_APPEND(TokCmp).append(" ");
    if (IsVariadic()) { SPP_STRING_APPEND(TokEllipsis); }
    SPP_STRING_APPEND(Name);
    SPP_STRING_APPEND(TokColon).append(" ");
    SPP_STRING_APPEND(CompType.Written);
    if (CompConstraint != nullptr) {
      SPP_STRING_APPEND_RAW(" ");
      SPP_STRING_APPEND(TokAnd).append(" ");
      SPP_STRING_APPEND(CompConstraint);
    }
    if (IsOptional()) {
      SPP_STRING_APPEND_RAW(" ");
      SPP_STRING_APPEND(TokAssign).append(" ");
      SPP_STRING_APPEND(CompDefault);
    }
  }
  else {
    if (IsVariadic()) { SPP_STRING_APPEND(TokEllipsis); }
    SPP_STRING_APPEND(Name);
    SPP_STRING_APPEND(TypeConstraints);
    if (IsOptional()) {
      SPP_STRING_APPEND(TokAssign);
      SPP_STRING_APPEND(TypeDefault);
    }
  }
  SPP_STRING_END;
}

auto spp::asts::GenericParameterAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &) -> void {
  IMPORT_UTILS;
  using utils::Visibility;

  if (_Scope == nullptr) { _Scope = sm.CurrentScope; }

  // An inherited parameter names its "sup" block's symbol; a
  // copy here would shadow it.
  if (IsInherited) { return; }

  // A comp parameter is a variable symbol for its constant in
  // the current scope (class / function).
  if (IsCompParam()) {
    auto sym = MakeUnique<VariableSymbol>(
      IdentifierAst::FromType(*Name), CompType.Written, sm.CurrentScope,
      VariableKind::GnCompParam, false, Visibility::kPublic);

    memory_state::StateOf(
      *sm.CurrentScope, *sym).InitializedBy(*this);
    if (*_ParamId == 0) { *_ParamId = NextGnParamId(); }
    sym->OwnParamId = *_ParamId;
    sym->IsVariadic = IsVariadic();
    sym->CompConstraints = _CompConstraints;
    RegisterGnCompParam(*sym);

    // Recorded as a type parameter's is (below), in the comp side's own slot: its name is an identifier, which
    // records its comp identity ("IdentifierAst::StampedCompId").
    sym->Name->StampCompId(ParamCompId(*_ParamId));
    sm.CurrentScope->AddVarSymbol(std::move(sym));
    return;
  }

  // A type parameter gets a scope of its own, as the type it stands for has:
  // its super scopes are those of the types its constraints name
  // ("sup_attachment::AttachGnConstraintScopes").
  auto &scope = *sm.Tree().TempScopes.emplace_back(MakeUnique<Scope>(
    ScopeBlockName::FromParts("generic-parameter-type", {Name->LastTypePart()}, PosStart()), *sm.CurrentScope));

  // Create the type symbol for the generic parameter.
  const auto sym = MakeShared<TypeSymbol>(
    AstCloneShared(Name->LastTypePart()), nullptr, &scope,
    sm.CurrentScope, TypeKind::GnTypeParam, Visibility::kPublic,
    ConventionTag::MOV, TypeConstraints->Constraints);
  sym->IsVariadic = IsVariadic();
  if (*_ParamId == 0) { *_ParamId = NextGnParamId(); }
  sym->OwnParamId = *_ParamId;
  RegisterGnTypeParam(*sym);

  // The declaration names this parameter, and so does every
  // argument group built from it: "FromParams" shares this
  // node, "GenericArgumentAst::FromSymbol" the symbol's. Stamping
  // both lets substitution match an occurrence to the argument
  // standing for it by identity ("ParamId"), rather than by
  // the name the two happen to share.
  Name->StampTypeId(NameTypeIdOf(*sym));
  sym->Name->StampTypeId(NameTypeIdOf(*sym));
  sm.CurrentScope->AddTypeSymbol(sym);

  scope.LinkedTypeSymbol = sym;
}

auto spp::asts::GenericParameterAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // A "use" of a class reaches the class's own parameters, which can be what
  // is being resolved.
  auto tm = sm.NewManagerAt(FromPtr(_Scope));
  if (not _DefaultPart.IsRunning()) { _DefaultPart.Reach(sm, [&] { _AnalyseDefault(tm, meta); }); }
  if (not _HeaderPart.IsRunning()) { _HeaderPart.Reach(sm, [&] { _AnalyseHeader(tm, meta); }); }
}

auto spp::asts::GenericParameterAst::AskDefault(
  Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  // Names a "use" brings in are not all there before.
  if (meta.CurrentStage < CompilerStage::kResolveDeclarations) { return; }
  _DefaultPart.Ask(
    site, FromPtr(_Scope), sm, meta, CompilerStage::kResolveDeclarations,
    [this](ScopeManager &own_sm, CompilerMetaData &own_meta) { _AnalyseDefault(own_sm, own_meta); });
}

auto spp::asts::GenericParameterAst::AskHeader(
  Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  if (_HeaderPart.IsRunning() or meta.CurrentStage < CompilerStage::kResolveDeclarations) { return; }
  _HeaderPart.Ask(
    site, FromPtr(_Scope), sm, meta, CompilerStage::kResolveDeclarations,
    [this](ScopeManager &own_sm, CompilerMetaData &own_meta) { _AnalyseHeader(own_sm, own_meta); });
}

auto spp::asts::GenericParameterAst::_AnalyseDefault(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // A default records what it means where it is written, as it
  // is read from wherever the parameter is bound: a type's
  // parts, or the comp generics a value names.
  if (TypeDefault != nullptr) {
    LinkAliasesIn(*TypeDefault, sm, meta);
    TypeDefault->Stage7_AnalyseSemantics(sm, meta);
    type_resolution::StampTypeParts(*TypeDefault, *sm.CurrentScope);
  }
  if (CompDefault != nullptr) { type_resolution::StampCompParts(*CompDefault, *sm.CurrentScope); }
}

auto spp::asts::GenericParameterAst::_AnalyseHeader(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // The parameter's symbol holds the same constraint nodes, so
  // has what they are recorded as here.
  if (IsTypeParam()) {
    TypeConstraints->Stage4_ResolveDeclarations(sm, meta);
    return;
  }

  // Resolve the type on the comp parameter, containing whatever
  // its analysis sets.
  const auto _meta_guard = MetaGuard(meta);

  // Check the type exists and qualify.
  // Todo: a method's "cmp p: Box[T]" (or "Self") in a generic
  //  sup keeps the sup's "T", unknown at the call (E26, located
  //  in std) - GenericParameterCompGenericClass.test_valid_comp_parameter_typed_by_the_class_generic.
  CompType.Resolve(sm, meta);

  // The constraint records what it names, as a default does,
  // and is split into its atoms here, each keyed where the group declares its parameters: a use can
  // be checked from the attachment of "sup" scopes on, before the
  // declaration's own stage 7 analyses it. An inherited copy names
  // its block's parameter, whose own declaration splits it. A
  // pack's holds per element, keyed with the pack standing for
  // the element checked ("cmp ..ws: U32 and ws > 0_u32").
  if (CompConstraint != nullptr) {
    type_resolution::StampCompParts(*CompConstraint, *sm.CurrentScope);
    if (not IsInherited) {
      auto atoms = Vec<ExpressionAst const*>();
      AtomsOf(*CompConstraint, atoms);
      _CompConstraints->clear();
      for (auto const *const atom : atoms) {
        // A chain ("0_uz < n < 4_uz") is one expression and an atom per pair: the "and" of them is its key.
        auto id = sm.CurrentScope->CompIdOf(*atom);
        for (; id->Kind == analyse::scopes::CompKey::Part::Op and id->Text == "and"; id = id->Kids[1]) {
          _CompConstraints->emplace_back(CompConstraintAtom{.Written = atom, .Id = id->Kids[0]});
        }
        _CompConstraints->emplace_back(CompConstraintAtom{.Written = atom, .Id = id});
      }
    }
  }
  // The symbol's type: "CompType", or for a template's pack "cmp ..ns: Bool" what a function pack of one element type
  // is, an open tuple of a hidden pack deriving from its element, so "..ns", "ns.0" and a forward of it are typed as a
  // function pack's are, and it is no value used whole ("(..ns)" is). Here, before any parameter's stage 7, so a
  // sibling's constraint naming the pack ("cmp m: U32 and m > ns.0") reads it as one. The hidden pack is minted once
  // per parameter: a copy of the group sharing its identity (a function's in its "$" block, "ShareParamId") has a
  // symbol of its own, which is the same pack. An instance binds the parameter to its tuple, so has nothing to declare.
  if (not IsInherited) {
    const auto sym = sm.CurrentScope->FindVarSymbol(FromPtr(IdentifierAst::FromType(*Name).get()));
    auto *const canon = IsVariadic() ? analyse::scopes::FindGnCompParamById(*_ParamId) : nullptr;
    if (canon != nullptr and canon->Kind == VariableKind::GnCompParam) {
      if (not canon->Pack.has_value()) {
        const auto hidden = packs::DeclareHiddenPack(
          "CompPackOf" + canon->Name->Val, *CompType.Get(), this, CompType.Written->PosStart(), *sm.CurrentScope);
        auto open = generate::common_types::TupleType(CompType.Written->PosStart(), Vec<Shared<TypeAst>>{hidden});
        open->Stage7_AnalyseSemantics(sm, meta);
        canon->Pack = analyse::scopes::PackInfo{.Element = CompType.Get()};
        canon->Type = std::move(open);
      }
      sym->Pack = canon->Pack;
      sym->Type = canon->Type;
    }
    else { sym->Type = CompType.Get(); }
  }

  // Ensure that the convention type doesn't have a
  // convention, as this violates second class borrow
  // rules.
  common_errors::RequireNotBorrowed(*CompType.Get(), *CompType.Written, "generic comp argument", sm);
}

auto spp::asts::GenericParameterAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // A type parameter analyses its name and any default.
  // Its constraints were analysed in stage 4, before sup
  // scopes load, which is too early for the constraints
  // of their own generic arguments, so they are analysed
  // again now that those can be checked.
  if (IsTypeParam()) {
    Name->Stage7_AnalyseSemantics(sm, meta);
    if (IsOptional()) { TypeDefault->Stage7_AnalyseSemantics(sm, meta); }
    if (TypeConstraints != nullptr) {
      for (auto const &constraint : TypeConstraints->Constraints) {
        constraint->Stage7_AnalyseSemantics(sm, meta);
      }
    }

    // A closed default is checked against the constraints where it
    // is declared, as a use taking it would be: "T: A = Bool" is an
    // error even if nothing uses it. One naming another parameter
    // ("T: A = Vec[U]"), or against a constraint that does ("T:
    // Add[U]"), is left to the uses, which bind that one too.
    if (not IsOptional() or TypeConstraints->Constraints.empty()) { return; }
    auto const &scope = *sm.CurrentScope;
    const auto default_id = scope.TypeIdOf(*TypeDefault);
    if (default_id == nullptr or not analyse::scopes::IsClosedTypeId(default_id)) { return; }
    const auto names_only_this = [&](Shared<TypeAst> const &constraint) {
      const auto id = scope.TypeIdOf(*constraint);
      if (id == nullptr) { return false; }
      auto const &named = analyse::scopes::ParamsNamedBy(id);
      return named.CompParams.empty() and genex::all_of(named.TypeParams, [&](auto p) { return p == *_ParamId; });
    };
    if (not genex::all_of(TypeConstraints->Constraints, names_only_this)) { return; }
    auto bindings = analyse::scopes::GenericSubst();
    bindings.Bind(*_ParamId, default_id);
    generic_inference::CheckTypeArgConstraint(*this, {{default_id, TypeDefault}}, scope, bindings, sm, meta);
    return;
  }

  // The constraint is the declaration's: an inherited copy names
  // its "sup" block's parameter, whose own analysis states it.
  if (CompConstraint != nullptr and not IsInherited) { _AnalyseCompConstraint(sm, meta); }

  // An optional comp parameter analyses its default, and
  // makes sure it is of the parameter's type.
  if (not IsOptional()) { return; }
  const auto value = AstClone(CompDefault.get());
  value->Stage7_AnalyseSemantics(sm, meta);
  if (not type_compare::Assignable(
    CompType.In(*sm.CurrentScope), value->InferTypeRef(sm, meta),
    *sm.CurrentScope, *sm.CurrentScope)) {
    const auto default_type = value->InferType(sm, meta);
    Raise<SppTypeMismatchError>(ERR_ARGS(*CompType.Written, *CompType.Get(), *CompDefault, *default_type));
  }

  // Folded too, to prove it is a constant even if nothing ever
  // uses it. The result is thrown away - a use site folds its own
  // copy. One naming another parameter ("m = n + 1_uz") is no
  // constant until instantiated, where it is folded as bound.
  const auto default_id = sm.CurrentScope->CompIdOf(*CompDefault);
  if (not analyse::scopes::IsClosedCompId(default_id)) { return; }
  auto tm = sm.NewManagerAt(FromPtr(sm.CurrentScope));
  const auto _meta_guard = MetaGuard(meta);
  value->EvaluateCompTime(tm, meta);

  // And checked against its own constraint, as a use taking it
  // would be: "cmp n: USize and n > 0_uz = 0_uz" is an error even
  // if nothing uses it. A constraint naming another parameter
  // ("cmp b: USize and b > a = 4_uz") is left to the uses, which
  // bind that one too, as a type default's is.
  if (_CompConstraints->empty()) { return; }
  auto const *const own = sm.CurrentScope->FindVarSymbol(FromPtr(IdentifierAst::FromType(*Name).get()));
  const auto names_only_this = [&](CompConstraintAtom const &atom) {
    return genex::all_of(
      comp_constraints::GnCompParamsNamedBy(*atom.Written, *sm.CurrentScope),
      [&](auto const *named) { return own != nullptr and named == own->AsBound(); });
  };
  if (not genex::all_of(*_CompConstraints, names_only_this)) { return; }
  auto bindings = analyse::scopes::GenericSubst();
  bindings.Bind(*_ParamId, default_id);
  generic_inference::CheckCompArgConstraint(
    *this, *CompDefault, *value, {}, *sm.CurrentScope, bindings, sm, meta);
}

auto spp::asts::GenericParameterAst::_AnalyseCompConstraint(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // A pack's constraint is read with its name standing for the
  // element checked, a comp parameter of the element type, in a
  // scope of its own below the group's.
  auto element_sm = Opt<ScopeManager>();
  if (IsVariadic()) {
    auto element_scope = MakeUnique<Scope>(
      ScopeBlockName::FromParts("comp-pack-element", {Name->LastTypePart()}, PosStart()), *sm.CurrentScope, *this);
    element_scope->AddVarSymbol(MakeUnique<VariableSymbol>(
      IdentifierAst::FromType(*Name), CompType.Get(), element_scope.get(), VariableKind::GnCompParam, false,
      utils::Visibility::kPublic));
    element_sm = sm.NewManagerAt(FromPtr(element_scope.get()));
    sm.Tree().TempScopes.emplace_back(std::move(element_scope));
  }
  auto *const read_sm = element_sm.has_value() ? &*element_sm : &sm;

  // A copy is analysed, as an expression of its own, as a comp
  // argument is: nothing the enclosing analysis set up applies,
  // and its target is "Bool".
  const auto constraint = AstClone(CompConstraint.get());

  // The written one's names are stamped (stage 4), and a stamp is
  // followed before the scope is: a pack's own name is the pack,
  // so it lets go of its stamp here to be the element.
  if (IsVariadic()) {
    ignore = type_predicates::AnyCompPart(*constraint, [this](IdentifierAst const &name) {
      if (name.StampedCompId() == analyse::scopes::ParamCompId(*_ParamId)) { name.StampCompId(nullptr); }
      return false;
    });
  }
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.ReturnTypeOverloadResolverType = nullptr;
    meta.ClearAssignmentTarget();
    meta.AllowPackWhole = false;
    meta.AssignmentTargetType = generate::common_types_precompiled::BOOL;
    constraint->Stage7_AnalyseSemantics(*read_sm, meta);
  }
  common_errors::RequireBool(*constraint, "comp generic constraint", *read_sm, meta);

  // Folded only where its parameters are bound, so whether it is a
  // compile-time value is read off its parts here.
  if (auto const *const runtime = FindRuntimePart(*constraint, *read_sm->CurrentScope, meta); runtime != nullptr) {
    Raise<SppCompTimeConstantError>(ERR_ARGS(*runtime));
  }
}

auto spp::asts::GenericParameterAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Only a comp parameter generates anything.
  if (IsTypeParam()) { return Ast::Stage11_CodeGen(sm, meta, ctx); }

  // The compile time constants' symbols need to be allocated
  // into the function. Start with "nullptr" value, to generate
  // the alloca. Generic instantiations of these functions will
  // then inject in the generic argument translations.
  auto cast_name = IdentifierAst::FromType(*Name);
  const auto sym = sm.CurrentScope->FindVarSymbol(FromPtr(cast_name.get()));
  const auto held_type = sym != nullptr and sym->Type != nullptr ? sym->Type : CompType.Get();
  const auto cmp = MakeUnique<CmpStatementAst>(
    SPP_NO_ANNOTATIONS, nullptr, std::move(cast_name), nullptr, held_type, nullptr, nullptr);
  cmp->GenerateGlobal(sm, meta, ctx);
  return nullptr;
}

SPP_MOD_END
