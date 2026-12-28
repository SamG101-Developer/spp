module;
#include <spp/macros.hpp>

module spp.asts.use_statement_ast;
import spp.asts.annotation_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.utils.ast_utils;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);

SPP_MOD_BEGIN
spp::asts::UseStatementAst::UseStatementAst(
  decltype(Annotations) &&annotations,
  decltype(TokUse) &&tok_use,
  decltype(OldType) old_type) :
  Annotations(std::move(annotations)),
  TokUse(std::move(tok_use)),
  OldType(std::move(old_type)),
  _Conversion(nullptr) {
}

spp::asts::UseStatementAst::~UseStatementAst() = default;

auto spp::asts::UseStatementAst::PosStart() const -> std::size_t {
  // Use the "use" token.
  return TokUse->PosStart();
}

auto spp::asts::UseStatementAst::PosEnd() const -> std::size_t {
  // Use the old type.
  return OldType->PosEnd();
}

auto spp::asts::UseStatementAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<UseStatementAst>(
    AstCloneVec(Annotations),
    AstClone(TokUse),
    AstCloneShared(OldType));
  ast->_Ctx = _Ctx;
  for (auto const &a : ast->Annotations) { a->SetAstCtx(FromPtr(ast.get())); }
  return ast;
}

auto spp::asts::UseStatementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Annotations, "\n");
  SPP_STRING_APPEND_RAW(not Annotations.empty() ? "\n" : "");
  SPP_STRING_APPEND(TokUse).append(" ");
  SPP_STRING_APPEND(OldType);
  SPP_STRING_END;
}

auto spp::asts::UseStatementAst::HeldAnnotations() -> Vec<Unique<AnnotationAst>>& {
  return _Conversion != nullptr ? _Conversion->Annotations : Annotations;
}

auto spp::asts::UseStatementAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Pre-process the annotations.
  Ast::Stage1_PreProcess(ctx);
  for (auto const &a : Annotations) { a->SetAstCtx(*this); }
}

auto spp::asts::UseStatementAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Create the type statement AST conversion.
  const auto new_type = shared_cast<TypeIdentifierAst>(
    OldType->LastTypePart()->WithoutGns());

  _Conversion = MakeUnique<TypeStatementAst>(
    std::move(Annotations), nullptr, new_type, nullptr, nullptr, AstCloneShared(OldType));
  _Conversion->MarkFromUseStatement();
  _Conversion->Stage2_GenTopLvlScopes(sm, meta);
}

auto spp::asts::UseStatementAst::Stage3_GenTopLvlAliases(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Generate the top-level alias for the converted type statement.
  _Conversion->Stage3_GenTopLvlAliases(sm, meta);
}

auto spp::asts::UseStatementAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Qualify the types in the conversion AST.
  _Conversion->Stage4_ResolveDeclarations(sm, meta);
}

auto spp::asts::UseStatementAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Load the super scopes for the conversion AST.
  _Conversion->Stage5_LoadSupScopes(sm, meta);
}

auto spp::asts::UseStatementAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Analyse the conversion AST.
  _Conversion->Stage7_AnalyseSemantics(sm, meta);
}

SPP_MOD_END
