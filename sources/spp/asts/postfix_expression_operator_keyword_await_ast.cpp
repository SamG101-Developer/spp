module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.postfix_expression_operator_keyword_await_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::PostfixExpressionOperatorKeywordAwaitAst::PostfixExpressionOperatorKeywordAwaitAst(
  decltype(TokDot) &&tok_dot,
  decltype(TokAwait) &&tok_await) :
  TokDot(std::move(tok_dot)),
  TokAwait(std::move(tok_await)),
  _MappedFn(nullptr) {
}

spp::asts::PostfixExpressionOperatorKeywordAwaitAst::~PostfixExpressionOperatorKeywordAwaitAst() = default;

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::PosStart() const -> std::size_t {
  // Use the "." token.
  return TokDot != nullptr
    ? TokDot->PosStart()
    : 0uz;
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::PosEnd() const -> std::size_t {
  // Use the "await" token.
  return TokAwait != nullptr
    ? TokAwait->PosEnd()
    : 0uz;
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<PostfixExpressionOperatorKeywordAwaitAst>(
    AstClone(TokDot),
    AstClone(TokAwait));
  ast->_MappedFn = _MappedFn;
  return ast;
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW(".");
  SPP_STRING_APPEND_RAW("await");
  SPP_STRING_END;
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  //
  IMPORT_UTILS;
  using generate::common_types_precompiled::FUT;

  // Already analysed => return early.
  if (_MappedFn != nullptr) { return; }

  // Check the lhs is an owned future. This is the only type
  // that can be "awaited" on; its type is only spelled out
  // for the error.
  const auto lhs_ref = Lhs->InferTypeRef(sm, meta);
  if (lhs_ref.KindSymbol() == nullptr
    or not lhs_ref.IsA(*FUT, *sm->CurrentScope)) {
    const auto lhs_type = Lhs->InferType(sm, meta);
    Raise<SppAwaitTargetNotFutureError>(ERR_ARGS(*TokAwait, *Lhs, *lhs_type));
  }

  // Map to the private "await_" method, so the wait
  // itself stays written in s++ rather than being built
  // here.
  auto name = MakeUnique<IdentifierAst>(PosStart(), "await_");
  auto field = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(
    nullptr, std::move(name));
  field->Source.Lowered = true;
  auto member_access = PostfixExpressionAst::NewOverAnalysedLhs(
    AstClone(Lhs), std::move(field));

  // Convert the "await_" field into a function call by
  // applying the "()"; there are no arguments that this
  // function can receive.
  auto arg_group = MakeUnique<FunctionCallArgumentGroupAst>(
    nullptr, Vec<Unique<FunctionCallArgumentAst>>(), nullptr);
  auto func_call = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    nullptr, std::move(arg_group), nullptr);
  func_call->Source.OriginalExpr = this;

  // Analyse the function call to the private "await_"
  // method, which the lowered access may call.
  _MappedFn = MakeUnique<PostfixExpressionAst>(
    std::move(member_access), std::move(func_call));
  _MappedFn->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  // Release what the future was keeping pinned, freeing up
  // any escaping borrows. A generator that comes out of the
  // future still holds them, so they pass to its new owner
  // instead. Todo: Maybe move into mem_utils?
  const auto handle = meta->AssignmentTarget;
  const auto handle_sym =
    handle != nullptr and type_predicates::IsTypeGenerator(InferTypeRef(sm, meta), *sm->CurrentScope)
    ? mem_utils::AssignmentTargetSymbol(*sm->CurrentScope, *meta) : nullptr;
  if (const auto lhs = Lhs->To<IdentifierAst>(); lhs != nullptr) {
    if (const auto sym = sm->CurrentScope->FindVarSymbolOutermost(*lhs).first; sym != nullptr) {
      auto &loans = memory_state::LoansOf(*sm->CurrentScope);
      if (handle_sym != nullptr) {
        memory_state::TransferLoans(loans, *sym, *handle_sym, mem_utils::IsBeingDeclared(handle_sym, *meta));
      }
      else { memory_state::ReleaseLoans(loans, *sym); }
    }
  }

  // Call the memory check on the mapped function. The borrows
  // are managed beforehand to stay uniform with standard mem
  // analysis rules.
  _MappedFn->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* {
  // Nothing of its own to emit: the wait is whatever "await_"
  // compiled to.
  return _MappedFn->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::InferType(
  ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> {
  // The type wrapped inside the "Fut[T]" object being awaited
  // on: "T".
  return _MappedFn->InferType(sm, meta);
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *meta) -> TypeRef {
  return _MappedFn->InferTypeRef(sm, meta);
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::ReadExpr(
  ExprSubst const &) const -> Unique<PostfixExpressionOperatorAst> {
  // Nothing inside the operator is an expression, so there is
  // nothing to substitute into.
  return MakeUnique<PostfixExpressionOperatorKeywordAwaitAst>(
    AstClone(TokDot), AstClone(TokAwait));
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::IsAllowedInDefault() const -> bool {
  // Waits on a future the way a call waits on its callee,
  // so nothing leaves the code it is in.
  return true;
}

auto spp::asts::PostfixExpressionOperatorKeywordAwaitAst::WalksOperand() const -> bool {
  // Checked through "await_", over the operand.
  return true;
}

SPP_MOD_END
