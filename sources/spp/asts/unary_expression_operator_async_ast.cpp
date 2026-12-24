module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.unary_expression_operator_async_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.async_utils;
import spp.analyse.utils.common_errors;
import spp.asts.closure_expression_capture_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.utils.ice;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::UnaryExpressionOperatorAsyncAst::UnaryExpressionOperatorAsyncAst(
  decltype(TokAsync) &&tok_async) :
  TokAsync(std::move(tok_async)),
  _TransformedFn(nullptr) {
}

spp::asts::UnaryExpressionOperatorAsyncAst::~UnaryExpressionOperatorAsyncAst() = default;

auto spp::asts::UnaryExpressionOperatorAsyncAst::PosStart() const -> std::size_t {
  // Use the "async" token.
  return TokAsync->PosStart();
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::PosEnd() const -> std::size_t {
  // Use the "async" token.
  return TokAsync->PosEnd();
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<UnaryExpressionOperatorAsyncAst>(
    AstClone(TokAsync));
  ast->_TransformedFn = AstClone(_TransformedFn);
  ast->_FutType = _FutType;
  return ast;
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::ToString() const -> Str {
  SPP_STRING_START;
  if (_TransformedFn != nullptr) {
    SPP_STRING_APPEND(_TransformedFn);
    SPP_STRING_END;
  }
  SPP_STRING_APPEND(TokAsync).append(" ");
  SPP_STRING_END;
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // Check that the right-hand-side to the "async" keyword is
  // a function call ast. This blocks things like "async 123".
  // Anything else is analysed first, as what is wrong with it
  // comes before it being no call.
  SPP_ASSERT(WrittenOperand != nullptr);
  auto inner_call = std::move(WrittenOperand);
  if (not IsFuncCall(*inner_call)) {
    inner_call->Stage7_AnalyseSemantics(sm, meta);
    common_errors::RequirePrimary(*inner_call, sm);
    Raise<SppAsyncTargetNotFunctionCallError>(ERR_ARGS(*TokAsync, *inner_call));
  }

  // "async f(a, b())" becomes "{ let $b = b(); Fut[T]::spawn(|caps a, $b| f(a, $b)) }".
  // What can be captured before the call is typed is, which leaves a
  // call over names, places and plain literals.
  auto &call = *inner_call->As<PostfixExpressionAst>();
  auto spawn = async_utils::AsyncSpawn(TokAsync->PosStart());
  spawn.BindTemporaryCallee(call, *sm.CurrentScope);
  for (auto const &arg : call.Op->As<PostfixExpressionOperatorFunctionCallAst>()->FnArgGroup->Args) {
    spawn.CaptureArg(*arg, *sm.CurrentScope);
  }

  if (not spawn.MayBind(call)) {
    _TransformedFn = _AnalyseSpawn(spawn, std::move(inner_call), sm, meta);
    return;
  }

  // The locals and the spawn are one scope, whose value is the
  // future. Its members are analysed here, not by the block, as the
  // spawn is made from what the locals are.
  const auto tok = [&spawn](const lex::SppTokenType type) {
    return TokenAst::NewEmpty(type, lex::TokToString(type), spawn.Pos);
  };
  auto block = MakeUnique<InnerScopeExpressionAst>(
    tok(lex::SppTokenType::TK_LEFT_CURLY_BRACE), Vec<Unique<StatementAst>>(),
    tok(lex::SppTokenType::TK_RIGHT_CURLY_BRACE));
  block->IsOperand = true;
  {
    const auto _scope_guard = sm.Open(ScopeBlockName::FromParts("async-block", {}, spawn.Pos), *block);
    sm.CurrentScope->IsOperandScope = true;
    auto future = _AnalyseSpawn(spawn, std::move(inner_call), sm, meta);
    block->Members = std::move(spawn.Locals);
    block->Members.emplace_back(std::move(future));
  }
  _TransformedFn = std::move(block);
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::_AnalyseSpawn(
  analyse::utils::async_utils::AsyncSpawn &spawn, Unique<ExpressionAst> &&call,
  ScopeManager &sm, CompilerMetaData &meta) -> Unique<ExpressionAst> {
  IMPORT_UTILS;
  const auto bind = [&](StatementAst &let) {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    let.Stage7_AnalyseSemantics(sm, meta);
    // Shown as the value written: the "let" is generated.
    RaiseIf<SppUnreachableCodeError>(
      let.Diverges(sm, meta), ERR_ARGS(*let.As<LetStatementInitializedAst>()->Val, *call));
  };
  for (auto const &let : spawn.Locals) { bind(*let); }

  // A copy of the call is analysed, in a scope of its own, for the
  // callee it resolves to and the type the future is of.
  _TypedCall = AstClone(call);
  {
    auto scope_name = ScopeBlockName::FromParts("async-operand", {}, _TypedCall->PosStart());
    const auto _scope_guard = sm.Open(std::move(scope_name), *this);
    _TypedCall->Stage7_AnalyseSemantics(sm, meta);
    common_errors::RequirePrimary(*_TypedCall, sm);
  }
  _FutType = generate::common_types::FutureType(spawn.Pos, _TypedCall->InferType(sm, meta));
  _FutType->Stage7_AnalyseSemantics(sm, meta);

  // The callee is captured the way the call uses it. A receiver that
  // moves out of a variable joins the locals, as the first of them.
  auto &written = *call->As<PostfixExpressionAst>();
  const auto bound = spawn.Locals.size();
  spawn.CaptureCallee(
    written, *_TypedCall->As<PostfixExpressionAst>()->Op->As<PostfixExpressionOperatorFunctionCallAst>(),
    *sm.CurrentScope);
  if (spawn.Locals.size() > bound) { bind(*spawn.Locals.front()); }

  // Copy the async flag into the original function for
  // memory borrow rules to correctly apply.
  written.Op->As<PostfixExpressionOperatorFunctionCallAst>()->MarkAsAsync(*this);

  // Analysed here so that codegen has a fully resolved call to emit.
  auto future = spawn.Build(_FutType, std::move(call));
  future->Stage7_AnalyseSemantics(sm, meta);
  return future;
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Stage 7 always builds the transformation, or raises; a
  // member that raised is not checked again.
  if (_TransformedFn == nullptr) {
    Ice(*this, *sm.CurrentScope, "async expression checked before it was lowered");
  }

  // Map the analysis to the inner transformation ast - the
  // mapped closure.
  _TransformedFn->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Generate the mapped object initialization, which handles
  // the sppc lowering.
  return _TransformedFn->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::InferType(
  ScopeManager &sm, CompilerMetaData &) -> Shared<TypeAst> {
  // The future type is built at stage 7, which every query follows.
  if (_FutType == nullptr) {
    Ice(*this, *sm.CurrentScope, "async expression typed before it was analysed");
  }
  return _FutType;
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // The future type is built as syntax ("Fut[T]"); resolved where it is read.
  const auto type = InferType(sm, meta);
  return type != nullptr ? TypeRef::Of(*type, *sm.CurrentScope) : TypeRef();
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::RebuildsOperand() const -> bool {
  // The closure is built from the call as written.
  return true;
}

SPP_MOD_END
