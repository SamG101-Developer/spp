module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.use_statement_variable_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.visibility_utils;
import spp.asts.annotation_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.strings;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::UseStatementVariableAst::UseStatementVariableAst(
  decltype(Annotations) &&annotations,
  decltype(TokUse) &&tok_use,
  decltype(OldVar) old_var) :
  Annotations(std::move(annotations)),
  TokUse(std::move(tok_use)),
  OldVar(std::move(old_var)),
  _Conversion(nullptr) {
}

spp::asts::UseStatementVariableAst::~UseStatementVariableAst() = default;

auto spp::asts::UseStatementVariableAst::PosStart() const -> std::size_t {
  // Use the "use" token.
  return TokUse->PosStart();
}

auto spp::asts::UseStatementVariableAst::PosEnd() const -> std::size_t {
  // Use the old variable.
  return OldVar->PosEnd();
}

auto spp::asts::UseStatementVariableAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<UseStatementVariableAst>(
    AstCloneVec(Annotations),
    AstClone(TokUse),
    AstClone(OldVar));
  ast->_Ctx = _Ctx;
  for (auto const &a : ast->Annotations) { a->SetAstCtx(FromPtr(ast.get())); }
  return ast;
}

auto spp::asts::UseStatementVariableAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Annotations, "\n");
  SPP_STRING_APPEND_RAW(not Annotations.empty() ? "\n" : "");
  SPP_STRING_APPEND(TokUse).append(" ");
  SPP_STRING_APPEND(OldVar);
  SPP_STRING_END;
}

auto spp::asts::UseStatementVariableAst::HeldAnnotations() -> Vec<Unique<AnnotationAst>>& {
  return _Conversion != nullptr ? _Conversion->Annotations : Annotations;
}

auto spp::asts::UseStatementVariableAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Pre-process the annotations.
  Ast::Stage1_PreProcess(ctx);
  for (auto const &a : Annotations) { a->SetAstCtx(*this); }
}

auto spp::asts::UseStatementVariableAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Create the conversion.
  // Todo: Error based on ordering. move this into stage 3?
  auto identifier = AstCloneShared(OldVar->ExprParts().back());
  _Conversion = MakeUnique<CmpStatementAst>(
    std::move(Annotations), nullptr, std::move(identifier), nullptr, nullptr, nullptr, AstClone(OldVar));
  _Conversion->MarkFromUseStatement();
  _Conversion->Stage2_GenTopLvlScopes(sm, meta);
}

auto spp::asts::UseStatementVariableAst::Stage3_GenTopLvlAliases(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  using namespace spp::analyse::errors;

  // Generate the top-level alias for the converted type statement. One that
  // finds only itself ("use main::a::k" in "main::a") names nothing.
  auto &import = *_Conversion->_AliasSymbol;
  const auto [target, scope] = sm.CurrentScope->FindVarSymbolOutermost(*OldVar);
  if (target != nullptr and target != &import) {
    // Another module's "use" is private to it, whatever its annotations, so
    // it is checked now, as the type form is ("TypeIdentifierAst::_CheckAccess").
    // So what is left is never an import itself.
    if (target->IsImport() and target->ScopeDefinedIn != nullptr) {
      analyse::utils::visibility_utils::CheckModuleMemberVisibility(
        *target, *OldVar, *target->ScopeDefinedIn, sm, meta);
    }

    // Take the kind of what is imported, and a function's mock type, which is
    // the compiler's and named from anywhere. A constant's is asked for.
    import.AliasSymbol = target->SharedFromThis<VariableSymbol>();
    import.Kind = target->Kind;
    if (target->Kind == VariableKind::Constant) { return; }
    _Conversion->Type.ResolveAs(target->TypeRefIn(*scope).Symbol->FqName(false));
    target->Type = _Conversion->Type.Get();
    import.Type = _Conversion->Type.Get();
    return;
  }

  // The alternatives are the constants the named namespace declares itself ("ns::x" reaches nothing its parents
  // declare), against the name looked for.
  auto query = OldVar->ToString();
  auto alternatives = Vec<Str>();
  if (const auto postfix = OldVar->To<PostfixExpressionAst>(); postfix != nullptr) {
    if (const auto access = postfix->Op->To<PostfixExpressionOperatorStaticMemberAccessAst>(); access != nullptr) {
      query = access->Name->Val;
      if (auto const *const ns_scope = sm.CurrentScope->FindNsScope(*postfix->Lhs); ns_scope != nullptr) {
        for (auto const *sym : ns_scope->GetAllVarSymbols(true)) {
          if (sym != &import) { alternatives.emplace_back(sym->Name->Val); }
        }
      }
    }
  }
  const auto closest_match = spp::utils::strings::ClosestMatch(query, alternatives);
  Raise<SppIdentifierUnknownError>(ERR_ARGS(*this, "constant variable", closest_match));
}

auto spp::asts::UseStatementVariableAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Load the super scopes for the conversion AST.
  _Conversion->Stage5_LoadSupScopes(sm, meta);
}

auto spp::asts::UseStatementVariableAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Analyse semantics for the conversion AST.
  _Conversion->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::UseStatementVariableAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check memory for the conversion AST.
  _Conversion->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::UseStatementVariableAst::Stage10_PreCodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Code gen for the conversion AST.
  return _Conversion->Stage10_PreCodeGen(sm, meta, ctx);
}

SPP_MOD_END
