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
import spp.analyse.utils.expr_utils;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.convention_ast;
import spp.asts.convention_mut_ast;
import spp.asts.convention_ref_ast;
import spp.asts.expression_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_positional_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.literal_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_argument_keyword_ast;
import spp.asts.object_initializer_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_type;
import spp.lex.lexer;
import spp.lex.tokens;
import spp.parse.parser_spp;
import spp.utils.ice;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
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
  ast->_TypedOperand = AstClone(_TypedOperand);
  ast->_FutType = _FutType;
  ast->_OperandScope = _OperandScope;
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

auto spp::asts::UnaryExpressionOperatorAsyncAst::_SkipOperandScope(
  ScopeManager &sm) const -> void {
  if (_OperandScope == nullptr) { return; }
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _OperandScope);
  sm.SkipSubtree(*sm.CurrentScope);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // The operand is analysed on a copy, in a scope of its own,
  // only to type the future.
  SPP_ASSERT(WrittenOperand != nullptr);
  auto scope_name = ScopeBlockName::FromParts("async-operand", {}, WrittenOperand->PosStart());
  sm.CreateAndMoveIntoNewScope(std::move(scope_name), *this);
  _OperandScope = sm.CurrentScope;
  _TypedOperand = AstClone(WrittenOperand);
  _TypedOperand->Stage7_AnalyseSemantics(sm, meta);
  common_errors::RequirePrimary(*_TypedOperand, sm);
  sm.MoveOutOfCurrentScope();

  // Check that the right-hand-side to the "async" keyword is
  // a function call ast. This blocks things like "async 123"
  // before any downstream errors occur.
  const auto rhs = _TypedOperand->To<PostfixExpressionAst>();
  const auto rhs_fn_call = rhs != nullptr
    ? rhs->Op->To<PostfixExpressionOperatorFunctionCallAst>()
    : nullptr;

  RaiseIf<SppAsyncTargetNotFunctionCallError>(
    rhs_fn_call == nullptr,
    ERR_ARGS(*TokAsync, *WrittenOperand));
  rhs_fn_call->MarkAsAsync(*this);

  // "async f(a, b)" becomes "Fut[T]::spawn(|| f(a, b))".

  // The future type wraps the target's type. Built once, here:
  // "InferType" answers it, and the spawn call is made on it.
  _FutType = generate::common_types::FutureType(
    TokAsync->PosStart(), _TypedOperand->InferType(sm, meta));
  _FutType->Stage7_AnalyseSemantics(sm, meta);
  auto fut_type = AstClone(_FutType);

  // Cast out the rhs into the function call asts, to begin
  // the closure transformation procedure.
  auto inner_call = std::move(WrittenOperand);
  const auto pristine = inner_call->As<PostfixExpressionAst>();
  const auto pristine_call = pristine->Op->As<PostfixExpressionOperatorFunctionCallAst>();

  // Temp helper methods until TokenAst is properly refactored
  // to handle stringification properly.
  const auto pos = TokAsync->PosStart();
  const auto tok = [pos](const lex::SppTokenType type) {
    return TokenAst::NewEmpty(type, lex::TokToString(type), pos);
  };

  // The prelude holds the "let" bindings made before the closure,
  // and the captures are what the closure takes from this frame.
  // A variable is captured once however many parts of the call
  // use it.
  auto prelude = Vec<Unique<StatementAst>>();
  auto captures = Vec<Unique<ClosureExpressionCaptureAst>>();
  auto const &scope = *sm.CurrentScope;

  // If the call target is an identifier, ie "async hello()",
  // then add the "hello" symbol into the captures - but only when
  // it names something in this frame ie a closure. A module
  // function needs nothing: it is a compile-time constant the
  // body resolves on its own, and capturing it would consume a
  // global. A closure is captured the way its call uses it: a
  // "FunMov" moved in, a "FunMut" by "&mut" and a "FunRef" by "&",
  // which the future holds until it is awaited, as it does a
  // borrowed argument (moved in, a "FunMut" carried its "&mut"
  // capture out of the frame: E85).
  if (const auto target = pristine->Lhs->To<IdentifierAst>(); target != nullptr) {
    const auto sym = scope.FindVarSymbol(FromPtr(target));
    if (sym != nullptr and sym->ScopeDefinedIn != scope.GetParentModule()) {
      const auto callee = rhs_fn_call->IndirectCallee();
      const auto conv = callee.has_value() ? callee->second : ConventionTag::MOV;
      auto capture_conv = conv == ConventionTag::MUT
        ? Unique<ConventionAst>(MakeUnique<ConventionMutAst>(nullptr, nullptr))
        : conv == ConventionTag::REF
        ? Unique<ConventionAst>(MakeUnique<ConventionRefAst>(nullptr))
        : nullptr;
      async_utils::CaptureOnce(captures, AstClone(target), std::move(capture_conv));
    }
  }

  // A runtime member access, "async a.b.c()" - a method on an
  // object - has a receiver, used the way the method's "self"
  // says - see "CaptureReceiver".
  else if (IsRuntimeMemberAccess(*pristine->Lhs)) {
    async_utils::CaptureReceiver(
      *pristine->Lhs->As<PostfixExpressionAst>(),
      FromPtr(rhs_fn_call->ResolvedProto()), scope, prelude, captures, pos);
  }

  // Any other postfix target - a static path, "Type::f" - is left
  // for the body. Anything else is an expression that produces the
  // callable - "async (chooser())()" - so it is evaluated here into
  // a local of its own, and that local is captured.
  else if (pristine->Lhs->To<PostfixExpressionAst>() == nullptr) {
    async_utils::CaptureMoved(pristine->Lhs, prelude, captures, pos);
  }

  for (auto const &arg : pristine_call->FnArgGroup->Args) {
    // A borrow - see "CaptureBorrow".
    if (arg->Conv != nullptr) {
      async_utils::CaptureBorrow(arg->Val, *arg->Conv, scope, prelude, captures, pos);
      continue;
    }

    // Pass literals in directly, no extra mapping needed
    // for these - they are temporary.
    if (arg->Val->To<LiteralAst>() != nullptr) { continue; }

    // Anything else is moved in ("CaptureMoved").
    async_utils::CaptureMoved(arg->Val, prelude, captures, pos);
  }

  // Copy the async flag into the original function for
  // memory borrow rules to correctly apply.
  pristine_call->MarkAsAsync(*this);

  // Create the closure, with its required parameters and
  // captures, and place the inner call into the closures
  // body. It'll look like "|caps ...| inner_call(arg1)" - no {}.
  auto param_group = MakeUnique<FunctionParameterGroupAst>(
    nullptr, Vec<Unique<FunctionParameterAst>>(), nullptr);
  auto capture_group = captures.empty()
    ? nullptr
    : MakeUnique<ClosureExpressionCaptureGroupAst>(
      tok(lex::SppTokenType::KW_CAPS), std::move(captures));
  auto pc_group = MakeUnique<ClosureExpressionParameterAndCaptureGroupAst>(
    tok(lex::SppTokenType::TK_VERTICAL_BAR), std::move(param_group),
    std::move(capture_group), tok(lex::SppTokenType::TK_VERTICAL_BAR));
  auto closure = MakeUnique<ClosureExpressionAst>(
    nullptr, std::move(pc_group), nullptr, nullptr, std::move(inner_call));
  closure->ForFuture = true;

  // "Fut[T]::spawn(<closure>)". Wrap the pre-generated closure
  // into the future's spawn method.
  auto method_name = MakeUnique<IdentifierAst>(0uz, "spawn");
  auto static_member = MakeUnique<PostfixExpressionOperatorStaticMemberAccessAst>(
    nullptr, std::move(method_name));
  auto pf = MakeUnique<PostfixExpressionAst>(
    std::move(fut_type), std::move(static_member));

  auto spawn_args = Vec<Unique<FunctionCallArgumentAst>>();
  spawn_args.emplace_back(MakeUnique<FunctionCallArgumentPositionalAst>(
    nullptr, nullptr, std::move(closure)));
  auto spawn_arg_group = MakeUnique<FunctionCallArgumentGroupAst>(
    tok(lex::SppTokenType::TK_LEFT_PARENTHESIS),
    std::move(spawn_args),
    tok(lex::SppTokenType::TK_RIGHT_PARENTHESIS));
  auto fn = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    nullptr, std::move(spawn_arg_group), nullptr);
  auto mapped = MakeUnique<PostfixExpressionAst>(
    std::move(pf), std::move(fn));

  // The prelude and the call are one scope: the locals are bound,
  // then the future is built from them, and the scope's value is
  // the future.
  if (prelude.empty()) {
    _TransformedFn = std::move(mapped);
  }
  else {
    prelude.emplace_back(std::move(mapped));
    auto block = MakeUnique<InnerScopeExpressionAst>(
      tok(lex::SppTokenType::TK_LEFT_CURLY_BRACE), std::move(prelude),
      tok(lex::SppTokenType::TK_RIGHT_CURLY_BRACE));
    block->IsOperand = true;
    _TransformedFn = std::move(block);
  }

  // Analysed here so that codegen has a fully resolved call to
  // emit.
  _TransformedFn->Stage7_AnalyseSemantics(sm, meta);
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
  _SkipOperandScope(sm);
  _TransformedFn->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Generate the mapped object initialization, which handles
  // the sppc lowering.
  _SkipOperandScope(sm);
  const auto value = _TransformedFn->Stage11_CodeGen(sm, meta, ctx);
  return value;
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

auto spp::asts::UnaryExpressionOperatorAsyncAst::IsAllowedInDefault() const -> bool {
  // Lowers into a closure => not allowed as a default.
  return false;
}

auto spp::asts::UnaryExpressionOperatorAsyncAst::RebuildsOperand() const -> bool {
  // The closure is built from the call as written.
  return true;
}

SPP_MOD_END
