module;
#include <spp/macros.hpp>

export module spp.asts.cmp_statement_ast;
import spp.analyse.utils.on_demand;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.module_member_ast;
import spp.asts.statement_ast;
import spp.asts.sup_member_ast;
import spp.asts.mixins.visibility_enabled_ast;
import spp.asts.utils.comp_value;
import spp.asts.utils.declared_type;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(CmpStatementAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::utils::body_facts, struct BodyFacts);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct AnnotationAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct UseStatementVariableAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// A compile time definition statement at either the module or
/// superimposition level. It is analogous to Rust's "const"
/// statement.
SPP_EXP_CLS struct spp::asts::CmpStatementAst final :
  StatementAst, ModuleMemberAst, SupMemberAst, mixins::VisibilityAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(CmpStatementAst);

  friend struct UseStatementVariableAst;
  // Todo: Generate a local one in stage 7, as "TypeStatementAst" does, and add local insertions into testing?

  /// The annotations applied to this cmp statement, typically
  /// access modifiers in this context.
  Vec<Unique<AnnotationAst>> Annotations;

  /// The "cmp" token, showing a compile time definition is
  /// being made.
  Unique<TokenAst> TokCmp;

  /// The name used to refer to the compile time definition,
  /// which must be unique within the scope.
  Shared<IdentifierAst> Name;

  /// The ":" token separating the name from the type.
  Unique<TokenAst> TokColon;

  /// The type the compile time definition holds. It must be
  /// specified rather than inferred, because the type must be
  /// known at a stage that completes before type-inference can
  /// be considered.
  utils::DeclaredType Type;

  /// The "=" token separating the type from the value.
  Unique<TokenAst> TokAssign;

  /// The value, evaluated at compile time, so it must be
  /// constant. It can be any expression valid in a compile time
  /// context, such as a literal or an object initialization
  /// that only uses compile time values. It settles in stage 7;
  /// one naming a generic has no value, and is kept as written.
  utils::CompValue Value;

  CmpStatementAst(
    decltype(Annotations) &&annotations,
    decltype(TokCmp) &&tok_cmp,
    decltype(Name) name,
    decltype(TokColon) &&tok_colon,
    Shared<TypeAst> type,
    decltype(TokAssign) &&tok_assign,
    Shared<ExpressionAst> value);

  ~CmpStatementAst() override;

  /// The facts of its value, once it is analysed
  /// ("CompilerMetaData::Facts").
  SPP_ATTR_NODISCARD auto Facts() const -> BodyFacts*;

  auto Stage1_PreProcess(Opt<Ast&> ctx) -> void override;

  auto Stage2_GenTopLvlScopes(ScopeManager &sm, CompilerMetaData &) -> void override;

  auto Stage4_ResolveDeclarations(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage10_PreCodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto MarkFromUseStatement() -> void;

  SPP_ATTR_NODISCARD auto IsFromUseStatement() const -> bool;

  /// Generate the global holding the constant, in the scope its type and value
  /// are read in: this statement's, or for the placeholder a "cmp" generic
  /// parameter makes (which has no value, and no scope), the one binding it.
  auto GenerateGlobal(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void;

  /// Resolve the type where it is written, if it is not yet: asked for by what
  /// reads this constant's type ("VariableSymbol::AskType") or imports it. One
  /// being resolved now is read as it is so far.
  auto AskType(Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;
  SPP_ATTR_NODISCARD auto TypePart() const -> analyse::utils::on_demand::DeclPart const& { return _TypePart; }

  /// Analyse and fold this constant now, if stage 7 has not reached it yet: a
  /// fold reads a constant's value, which may be written below or in another
  /// module. Stage 7 finds it done on reaching it. One still being analysed (a
  /// value that reads itself) has none, so "site" is raised as non-constant.
  auto AnalyseAhead(Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

private:
  bool _FromUseStatement;

  /// The type: resolved, or for an import, taken from what it names.
  analyse::utils::on_demand::DeclPart _TypePart;

  auto _ResolveType(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The value: analysed, checked against the type, and folded.
  analyse::utils::on_demand::DeclPart _ValuePart;

  /// "Facts".
  Unique<BodyFacts> _Facts;

  /// Stage 7 in the statement's own scope: the value analysed, checked against the type, and folded.
  auto _AnalyseValue(ScopeManager &sm, CompilerMetaData &meta) -> void;

  Shared<VariableSymbol> _AliasSymbol;

  /// The scope this declaration opened ("GetAstScope").
  Scope *_Scope = nullptr;

  auto _ScopeSlot() -> Scope** override;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::CmpStatementAst)
