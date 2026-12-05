module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.local_variable_destructure_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.destructure_utils;
import spp.analyse.utils.type_predicates;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_case;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_variant;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LocalVariableDestructureAst::LocalVariableDestructureAst(
  decltype(TokL) &&tok_l,
  decltype(Elems) &&elems,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Elems(std::move(elems)),
  TokR(std::move(tok_r)) {
}

spp::asts::LocalVariableDestructureAst::~LocalVariableDestructureAst() = default;

auto spp::asts::LocalVariableDestructureAst::_CloneInto(
  LocalVariableDestructureAst &clone) const -> void {
  clone._NewAsts = AstCloneVec(_NewAsts);
  clone._TmpName = AstCloneShared(_TmpName);
  clone._FromCasePattern = _FromCasePattern;
}

auto spp::asts::LocalVariableDestructureAst::_PatternString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_EXTEND(Elems, ", ");
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::LocalVariableDestructureAst::BindsByMove() const -> bool {
  return genex::any_of(Elems, [](auto const &elem) { return elem->BindsByMove(); });
}

auto spp::asts::LocalVariableDestructureAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  destructure_utils::DestructureStage8(
    *this, _NewAsts, _TmpName, _CondLet.get(), _FromCasePattern, *sm, meta);
}

auto spp::asts::LocalVariableDestructureAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  // Generate the value into the hidden temporary once, before
  // anything indexes it.
  IMPORT_UTILS;
  const auto _meta_guard = MetaGuard(meta);
  const auto llvm_subject = meta->LetStatementPrecomputedValue;
  meta->LetStatementPrecomputedValue = nullptr;
  if (_TmpName != nullptr) {
    codegen::EmitDestructureTemp(_TmpName, llvm_subject, *sm, meta, ctx);
  }

  // A narrowing "let" from an object pattern. _FlowSymbol replaced
  // _CondSymbol in the symbol table (same scope, same string key),
  // so the single identifier's Stage 11 inside _CondLet already sets
  // _FlowSymbol's storage.
  if (_CondLet != nullptr) {
    _CondLet->Stage11_CodeGen(sm, meta, ctx);

    // Narrowing the type is not enough on its own when the value is a variant: its members live behind the
    // discriminant, so a member read against the variant's own address lands on the discriminant rather than on the
    // field. The flow symbol is given its own llvm info to write into, because it shares the condition's up to here
    // and narrowing through that would move the condition itself onto the payload. The address is found as a case
    // pattern's is, level by level ("codegen::NarrowedPayloadPtr").
    if (_FlowSymbol != nullptr and _CondSymbol != nullptr and _CondSymbol->LlvmInfo->Alloca != nullptr
      and type_predicates::IsTypeVariant(
        TypeRef::ForKindCheck(*_CondSymbol->Type->WithoutConvention(), *sm->CurrentScope), *sm->CurrentScope)) {
      const auto payload = codegen::NarrowedPayloadPtr(
        _CondSymbol->LlvmInfo->Alloca, _CondSymbol->Type, _FlowSymbol->Type, *sm->CurrentScope, "destructure", ctx);
      _FlowSymbol->LlvmInfo = MakeShared<codegen::LlvmVarSymbolInfo>();
      _FlowSymbol->LlvmInfo->Alloca = payload;
    }
  }

  // Generate the "let" statements for each element.
  for (auto const &ast : _NewAsts) { ast->Stage11_CodeGen(sm, meta, ctx); }
  return nullptr;
}

auto spp::asts::LocalVariableDestructureAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  destructure_utils::DestructureEvaluateCompTime(_NewAsts, _TmpName, _CondLet.get(), *sm, meta);
}

auto spp::asts::LocalVariableDestructureAst::ExtractNames() const -> Vec<Shared<IdentifierAst>> {
  // Walk the nested bindings for variable names.
  IMPORT_UTILS;
  return destructure_utils::GetNestedBindingIdentifiers(Elems);
}

auto spp::asts::LocalVariableDestructureAst::ExtractName() const -> Shared<IdentifierAst> {
  // No single identifier for destructured bindings.
  IMPORT_UTILS;
  return destructure_utils::UnmatchableSingleIdentifier(PosStart());
}

SPP_MOD_END
