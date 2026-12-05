module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.case_pattern_variant_destructure_object_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_object_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_type;
import spp.codegen.llvm_variant;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.uid;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CasePatternVariantDestructureObjectAst::CasePatternVariantDestructureObjectAst(
  decltype(Type) type,
  decltype(TokL) &&tok_l,
  decltype(Elems) &&elems,
  decltype(TokR) &&tok_r) :
  CasePatternVariantDestructureAst(std::move(tok_l), std::move(elems), std::move(tok_r)),
  Type(std::move(type)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokL, lex::SppTokenType::TK_LEFT_PARENTHESIS, "(");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokR, lex::SppTokenType::TK_RIGHT_PARENTHESIS, ")");
}

spp::asts::CasePatternVariantDestructureObjectAst::~CasePatternVariantDestructureObjectAst() = default;

auto spp::asts::CasePatternVariantDestructureObjectAst::FromType(
  Shared<TypeAst> const &type) -> Unique<CasePatternVariantDestructureObjectAst> {
  // Build a destructure from a type, ie from "T" to make
  // "T()" for "case x of { T() { ... } }"
  auto empty_elems = Vec<Unique<CasePatternVariantAst>>{};
  return MakeUnique<CasePatternVariantDestructureObjectAst>(
    type, nullptr, std::move(empty_elems), nullptr);
}

auto spp::asts::CasePatternVariantDestructureObjectAst::PosStart() const -> std::size_t {
  // Use the type.
  return Type->PosStart();
}

auto spp::asts::CasePatternVariantDestructureObjectAst::PosEnd() const -> std::size_t {
  // Use the ")" token.
  return TokR->PosEnd();
}

auto spp::asts::CasePatternVariantDestructureObjectAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto c = MakeUnique<CasePatternVariantDestructureObjectAst>(
    AstClone(Type),
    AstClone(TokL),
    AstCloneVec(Elems),
    AstClone(TokR));
  _CloneInto(*c);
  return c;
}

auto spp::asts::CasePatternVariantDestructureObjectAst::ToString() const -> Str {
  return (Type != nullptr ? Type->ToString() : Str()) + _PatternString();
}

auto spp::asts::CasePatternVariantDestructureObjectAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;

  // Handle "@" in the condition and move into it. Todo is
  // this still needed? It helps with the variant breakdown
  // within the deref type.
  auto *mapped_cond = meta->CaseCondition;
  if (IsDeref(mapped_cond)) {
    auto *const inner = mapped_cond->To<PostfixExpressionAst>()->Lhs.get();
    if (inner->To<IdentifierAst>() != nullptr) { mapped_cond = inner; }
  }

  // All factors type analysis. The arguments not written are the
  // subject's member of this class ("case o is Some(val)").
  Type = type_resolution::AnalyseInferredType(
    *Type, {.Subject = meta->CaseCondition->InferType(sm, meta)}, *sm, *meta);

  // Flow-type the case condition (when it's a simple
  // identifier) so that the member-access bindings inside
  // _MappedLet, and the branch's body, resolve against the
  // narrowed variant type (Pass[T] rather than the outer
  // declared type Res[T,E] for example).
  const auto cond_as_id = mapped_cond->To<IdentifierAst>();
  auto *const cond_sym = cond_as_id != nullptr ? sm->CurrentScope->FindVarSymbol(cond_as_id) : nullptr;
  _CondSymbol = cond_sym != nullptr ? cond_sym->SharedFromThis<VariableSymbol>() : nullptr;
  const auto cond_ref = _CondSymbol != nullptr ? _CondSymbol->TypeRefIn(*sm->CurrentScope) : TypeRef();
  if (_CondSymbol != nullptr and type_predicates::IsTypeVariant(cond_ref, *sm->CurrentScope)) {
    const auto type_ref = TypeRef::Of(*Type, *sm->CurrentScope);
    RaiseIf<SppTypeMismatchError>(
      not type_compare::Assignable(cond_ref, type_ref, *sm->CurrentScope, *sm->CurrentScope),
      ERR_ARGS(*meta->CaseCondition, *_CondSymbol->Type, *Type, *Type));
    _FlowSymbol = MakeShared<VariableSymbol>(*_CondSymbol);
    _FlowSymbol->LlvmInfo = _CondSymbol->LlvmInfo;

    // A view of the subject, held as the member it narrows to
    // ("regions::IsView", "o.<Some[T]>"): using the narrowed name
    // uses that part of the subject, which keeps owning it.
    _FlowSymbol->Type = Type;
    _FlowSymbol->Kind = VariableKind::FlowNarrowing;
    _FlowSymbol->ViewRoot = _CondSymbol.get();
    _FlowSymbol->ViewSteps = {type_members::VariantMemberStep(type_ref)};

    if (Type->GetConvention() != nullptr) { _FlowSymbol->MemInfo->AstBorrowed = Type.get(); }
    _DeclareFlowSymbol(*sm);
  }

  _AnalyseDestructure(mapped_cond, sm, meta);
}

auto spp::asts::CasePatternVariantDestructureObjectAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;

  // The narrowed subject is declared here, before the
  // bindings (which may reuse its name: "is Some(val)"
  // on "val").
  _DeclareFlowSymbol(*sm);
  CasePatternVariantDestructureAst::Stage8_CheckMemory(sm, meta);
}

auto spp::asts::CasePatternVariantDestructureObjectAst::_LiveCondSymbol() const -> VariableSymbol const* {
  // Looked up in the scope the subject was declared in, not the
  // current one: this branch's own scope holds the narrowed symbol
  // under that same name.
  auto const *const declared_in = _CondSymbol->ScopeDefinedIn;
  return declared_in != nullptr ? declared_in->FindVarSymbol(_CondSymbol->Name.get()) : nullptr;
}

auto spp::asts::CasePatternVariantDestructureObjectAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* {
  // Whether the subject holds what this pattern names is the
  // "case"'s plan's to check ("pattern_solver::Solve"); this points the
  // narrowed subject at the member's payload, where the bindings
  // read from, and introduces the bindings.
  IMPORT_UTILS;

  // A flow symbol only exists for a variant condition, whose
  // members live behind the discriminant, so the narrowed
  // bindings index from the payload buffer rather than from
  // the variant's base address.
  if (_FlowSymbol and _CondSymbol) {
    // The subject's storage is read through the symbol the
    // scope holds now, not the one captured during analysis.
    // A second binding of the same name in the same scope
    // is a second symbol but still one table entry, and
    // storage is allocated onto whichever symbol that entry
    // names - so the captured one can be superseded and left
    // with none, which is what two "case" blocks over two
    // values both called "ip" used to crash on.
    if (const auto live_sym = _LiveCondSymbol();
      _CondSymbol->LlvmInfo->Alloca == nullptr and live_sym != nullptr and live_sym->LlvmInfo->Alloca != nullptr) {
      _CondSymbol->LlvmInfo = live_sym->LlvmInfo;
    }
    SPP_ASSERT(_CondSymbol->LlvmInfo->Alloca != nullptr);

    const auto current_ptr = codegen::NarrowedPayloadPtr(
      _CondSymbol->LlvmInfo->Alloca, _CondSymbol->Type, Type, *sm->CurrentScope, "case.pattern", ctx);

    // Set the alloca into the flow symbol (more precisely typed).
    // The flow symbol shares the condition symbol's llvm info up
    // to this point, so it is given its own here: writing the
    // payload address through the shared info would narrow the
    // condition symbol itself onto the payload for the remainder
    // of the enclosing function.
    _FlowSymbol->LlvmInfo = MakeShared<codegen::LlvmVarSymbolInfo>();
    _FlowSymbol->LlvmInfo->Alloca = current_ptr;
    _DeclareFlowSymbol(*sm);
  }

  return CasePatternVariantDestructureAst::Stage11_CodeGen(sm, meta, ctx);
}

auto spp::asts::CasePatternVariantDestructureObjectAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // The narrowed subject holds the subject's comptime value: it
  // was copied at stage 7, before the subject had one, and the
  // bindings read through it.
  if (_FlowSymbol != nullptr and _CondSymbol != nullptr and _CondSymbol->ScopeDefinedIn != nullptr) {
    const auto live_sym = _LiveCondSymbol();
    const auto &value = live_sym != nullptr ? live_sym->CompTimeValue : _CondSymbol->CompTimeValue;
    _FlowSymbol->CompTimeValue = AstClone(value);
  }

  // Resolve the mapped "let"; the "case"'s plan checks the tags
  // and the literals.
  _DeclareFlowSymbol(*sm);
  CasePatternVariantDestructureAst::EvaluateCompTime(sm, meta);
}

auto spp::asts::CasePatternVariantDestructureObjectAst::ConvToVar(
  CompilerMetaData *meta) -> Unique<LocalVariableAst> {
  // The "let" destructure of the same shape, tagged as from a case pattern.
  auto var = MakeUnique<LocalVariableDestructureObjectAst>(
    AstCloneShared(Type), AstClone(TokL), _ElemsToVars(meta), AstClone(TokR));
  var->MarkFromCasePattern();
  return var;
}

auto spp::asts::CasePatternVariantDestructureObjectAst::_DeclareFlowSymbol(
  ScopeManager &sm) const -> void {
  // Every walk declares the narrowed subject where the pattern
  // is, as Stage 7 did: a binding of the same name after it
  // replaced it in the table, and the bindings' own values read
  // it (cleaned by scope endings).
  if (_FlowSymbol != nullptr) {
    sm.CurrentScope->AddVarSymbol(_FlowSymbol);
  }
}

SPP_MOD_END
