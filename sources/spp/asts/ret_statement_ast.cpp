module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.ret_statement_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.default_values;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.self_type;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_join;
import spp.analyse.utils.type_resolution;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.LlvmMaterialize;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_type;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::RetStatementAst::RetStatementAst(
  decltype(TokRet) &&tok_ret,
  decltype(Expr) &&val) :
  TokRet(std::move(tok_ret)),
  Expr(std::move(val)),
  _RetType(nullptr) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokRet, lex::SppTokenType::KW_RET, "ret", Expr ? Expr->PosStart() : 0);
  Source._OriginalRetType = nullptr;
}

spp::asts::RetStatementAst::~RetStatementAst() = default;

auto spp::asts::RetStatementAst::PosStart() const -> std::size_t {
  // Use the "ret" token.
  return TokRet->PosStart();
}

auto spp::asts::RetStatementAst::PosEnd() const -> std::size_t {
  // Use the expression if it exists, otherwise use the "ret" token.
  return Expr ? Expr->PosEnd() : TokRet->PosEnd();
}

auto spp::asts::RetStatementAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto r = MakeUnique<RetStatementAst>(
    AstClone(TokRet),
    AstClone(Expr));
  return r;
}

auto spp::asts::RetStatementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokRet).append(" ");
  SPP_STRING_APPEND(Expr);
  SPP_STRING_END;
}

auto spp::asts::RetStatementAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;
  using generate::common_types_precompiled::VoidAt;

  default_values::RequireNotInDefault(*this, sm, meta);

  // Analyse the expression.
  if (Expr != nullptr) { common_errors::RequirePrimary(*Expr, sm); }

  // Check the enclosing function is a subroutine and not a subroutine, if a value is being returned.
  const auto function_flavour = meta.EnclosingFnFlavour;
  RaiseIf<SppCoroutineContainsReturnStatementError>(
    meta.EnclosingFnKind != meta::FnKind::kSubroutine and Expr != nullptr,
    ERR_ARGS(*function_flavour, *TokRet));

  // What is returned into: the enclosing function's return type, with "Self"
  // read where it is written. Closures have no declared return type (it is
  // inferred from the "ret" expression), so there may be none. A bare "ret" is
  // checked against it too, as a "Void": it was checked against "Void" itself,
  // so "fun f() -> S32 { ret }" passed analysis.
  auto ret_target = meta.EnclosingFnRetType;
  if (ret_target != nullptr) {
    ret_target = self_type::SubstituteSelf(
      *ret_target, FromPtr(sm.CurrentScope->FindEnclosingSelfType().get()), *sm.CurrentScope, sm, meta);
  }

  // Analyse the expression if it exists, and determine the type of the expression.
  auto expr_type = VoidAt(PosStart());
  _RetType = ret_target != nullptr ? ret_target : VoidAt(PosStart());
  Source._OriginalRetType = meta.EnclosingFnSourceRetType;
  if (Expr != nullptr) {
    const auto _meta_guard = MetaGuard(meta);

    // For case conditions, we need an assignment target in case of variants.
    meta.AssignmentTargetType = ret_target;
    meta.AssignmentTarget = meta.AssignmentTargetType
      ? IdentifierAst::FromType(*meta.AssignmentTargetType)
      : nullptr;
    SPP_RETURN_TYPE_OVERLOAD_HELPER(Expr.get()) {
      meta.ReturnTypeOverloadResolverType = meta.AssignmentTargetType != nullptr
        ? MakeShared<TypeRef>(
          TypeRef::Of(*meta.AssignmentTargetType, *sm.CurrentScope))
        : nullptr;
    }

    Expr->Stage7_AnalyseSemantics(sm, meta);
    expr_type = Expr->InferType(sm, meta);
  }

  // Functions provide the return type; a closure with none written has its "ret"s agree on one ("ClosureRetJoin"),
  // which each is generated into once the closure knows it (no "_RetType" of its own). A value that diverges ("!")
  // is no value.
  if (meta.EnclosingFnRetType == nullptr) {
    _RetType = nullptr;
    if (meta.ClosureRetJoin != nullptr and meta.EnclosingFnKind == meta::FnKind::kSubroutine) {
      Ast const &site = Expr != nullptr ? *Expr->To<Ast>() : *TokRet->To<Ast>();
      meta.ClosureRetJoin->Give(site, expr_type, *sm.CurrentScope, expr_type->IsNeverType());
    }
    return;
  }

  // Type check the expression type against the return type of the enclosing subroutine.
  if (meta.EnclosingFnKind == meta::FnKind::kSubroutine) {
    const auto direct_match = type_compare::Assignable(
      TypeRef::Of(*_RetType, *meta.EnclosingFnScope), TypeRef::Of(*expr_type, *sm.CurrentScope),
      *meta.EnclosingFnScope, *sm.CurrentScope);
    const auto expr_for_err = Expr ? Expr->To<Ast>() : TokRet->To<Ast>();
    RaiseIf<SppTypeMismatchError>(
      not direct_match,
      ERR_ARGS(Source._OriginalRetType != nullptr ? *Source._OriginalRetType : *_RetType, *_RetType, *expr_for_err,
        *expr_type));

    // A function named as the value stands for the overload the
    // return type asks for.
    if (Expr != nullptr) {
      fn_values::InstantiateFnValue(
        TypeRef::Of(*expr_type, *sm.CurrentScope),
        TypeRef::Of(*_RetType, *sm.CurrentScope), sm, meta);
    }
  }
}

auto spp::asts::RetStatementAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // Ensure the argument isn't moved or partially moved (for all conventions)
  if (Expr != nullptr) {
    // Named as the target, as code generation names it, so that a
    // coroutine created straight into the return is known to be
    // leaving the function with whatever it borrows.
    {
      const auto _meta_guard = MetaGuard(meta);
      if (meta.AssignmentTarget == nullptr) {
        meta.AssignmentTarget = mem_utils::ReturnTarget(TokRet->PosStart());
      }
      // What the value is returned as: whether it can carry a borrow out ("ClosureExpressionCaptureGroupAst").
      meta.EnclosingFnRetType = _RetType;
      Expr->Stage8_CheckMemory(sm, meta);
    }
    mem_utils::ValidateSymbolMemory(*Expr, *TokRet, sm, meta);
    mem_utils::RequireNoLoansLeave(*Expr, *TokRet, sm);
  }

  // A "ret" leaves every scope up to the function at once, so no
  // closing brace is ever reached for them and their own scope-exit
  // checks never run against this path. Checked after the returned
  // value moves, so returning a value counts as consuming it.
  meta.Facts->Leaving.Set(*this, drop_utils::OwnedUpToFn(*TokRet, sm, meta));
}

auto spp::asts::RetStatementAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  return EmitReturn(FromPtr(Expr.get()), _RetType, *this, sm, meta, ctx, meta.Facts->Leaving.Of(*this));
}

auto spp::asts::RetStatementAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Mark the frame as returned either way, so the statements after the "case" this "ret" may sit inside are not
  // resolved on top of it.
  meta.CompTimeReturned = true;
  if (Expr == nullptr) { return; }

  // Resolve the expression.
  Expr->EvaluateCompTime(sm, meta);
}

auto spp::asts::RetStatementAst::EmitReturn(
  Opt<ExpressionAst&> expr, Shared<TypeAst> const &ret_type_written, Ast const &site, ScopeManager &sm,
  CompilerMetaData &meta, codegen::LlvmCtx &ctx, analyse::utils::drop_utils::OwnedScopes const &owned) -> llvm::Value* {
  IMPORT_UTILS;
  // A function returning a variant may return any one of its members, or a narrower variant, so the value has to be
  // coerced into the return variant before it leaves the function.
  const auto ret_type = ret_type_written != nullptr
    ? ret_type_written
    : meta.EnclosingFnRetType;

  auto wrap_variant = [&](llvm::Value *llvm_ret_val) -> llvm::Value* {
    if (llvm_ret_val == nullptr or ret_type == nullptr) { return llvm_ret_val; }
    const auto ret_ref = TypeRef::Of(*ret_type, *sm.CurrentScope);
    const auto expr_ref = expr->InferTypeRef(sm, meta);
    return codegen::CoerceToSlot(llvm_ret_val, ret_ref, expr_ref, sm, "ret.variant", ctx);
  };

  // The returned value is produced first, while everything it
  // reads is still alive. It is always generated, even when it
  // is discarded below, because it may have side effects that
  // have to happen before the function returns.
  const auto _meta_guard = MetaGuard(meta);
  auto llvm_ret_val = static_cast<llvm::Value*>(nullptr);
  if (expr.has_value()) {
    meta.AssignmentTargetType = ret_type;
    if (meta.AssignmentTarget == nullptr) {
      meta.AssignmentTarget = mem_utils::ReturnTarget(site.PosStart());
    }
    llvm_ret_val = expr->Stage11_CodeGen(sm, meta, ctx);
  }

  // Then every scope between here and the function's own runs
  // what it deferred, and control leaves.
  codegen::EmitTemporaryDrops(meta.TemporaryBase, sm, meta, ctx);
  codegen::EmitScopeExit(*meta.EnclosingFnScope->Parent, sm, meta, ctx, owned);

  // A "GenOnce" gives back what it yields, and its "gen" leaves the body
  // (the rest of a block after one is not generated): a "ret" generated
  // there is on a path that never yielded ("case c { ret }" before the
  // "gen"), with nothing to give back. "gen" itself leaves through here too.
  RaiseIf<SppGenOnceFinishesWithoutYieldingError>(
    meta.EnclosingFnKind == meta::FnKind::kOnce and
    site.To<RetStatementAst>() != nullptr, ERR_ARGS(site));

  // Inside a coroutine, "ret" ends the generator rather than
  // returning anything (stage 7 rejects one carrying a value),
  // so it leaves the body the same way running off the end
  // does: control joins the one final suspend.
  if (meta.LlvmGenerator != nullptr and meta.LlvmGenerator->FinalBlock != nullptr) {
    ctx.Builder.CreateBr(meta.LlvmGenerator->FinalBlock);
    return nullptr;
  }

  // The value, coerced into a variant return type. A generic instantiated to return "Void" lowers to a function
  // returning void whose body still reads "ret <expr>": it returns nothing.
  const auto returns_void = ctx.Builder.GetInsertBlock()->getParent()->getReturnType()->isVoidTy();
  codegen::EmitFnReturn(expr.has_value() and not returns_void ? wrap_variant(llvm_ret_val) : nullptr, ctx);
  return nullptr;
}

auto spp::asts::RetStatementAst::Diverges(
  ScopeManager &, CompilerMetaData &) -> bool {
  // A "ret" always leaves the function.
  return true;
}

SPP_MOD_END
