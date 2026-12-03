module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.closure_expression_capture_group_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.asts.ast;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.uid;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
auto spp::asts::ClosureExpressionCaptureGroupAst::NewEmpty() -> Unique<ClosureExpressionCaptureGroupAst> {
  // Empty.
  return MakeUnique<ClosureExpressionCaptureGroupAst>(
    nullptr, decltype(Captures)());
}

spp::asts::ClosureExpressionCaptureGroupAst::ClosureExpressionCaptureGroupAst(
  decltype(TokCaps) &&tok_caps,
  decltype(Captures) &&captures) :
  TokCaps(std::move(tok_caps)),
  Captures(std::move(captures)) {
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokCaps, SppTokenType::KW_CAPS, "caps");
}

spp::asts::ClosureExpressionCaptureGroupAst::~ClosureExpressionCaptureGroupAst() = default;

auto spp::asts::ClosureExpressionCaptureGroupAst::PosStart() const -> std::size_t {
  // Use the "caps" token.
  return TokCaps != nullptr ? TokCaps->PosStart() : Captures.empty() ? 0 : Captures.front()->PosStart();
}

auto spp::asts::ClosureExpressionCaptureGroupAst::PosEnd() const -> std::size_t {
  // Use the final capture.
  return not Captures.empty() ? Captures.back()->PosEnd() : TokCaps != nullptr ? TokCaps->PosEnd() : 0;
}

auto spp::asts::ClosureExpressionCaptureGroupAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ClosureExpressionCaptureGroupAst>(
    AstClone(TokCaps),
    AstCloneVec(Captures));
}

auto spp::asts::ClosureExpressionCaptureGroupAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokCaps).append(" ");
  SPP_STRING_EXTEND(Captures, ", ");
  SPP_STRING_END;
}

auto spp::asts::ClosureExpressionCaptureGroupAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Add the capture variables after analysis, otherwise their
  // symbol checks refer to the new captures, not the original
  // asts from the argument group analysis.
  for (auto const &cap : Captures) {
    // Create a "let" statement to insert the symbol into the
    // current scope.
    auto cap_val = AstClone(cap->Val->To<IdentifierAst>());
    const auto let = MakeLet(AstClone(cap_val), AstClone(cap->Val));

    // A generic parameter bound to a callable is called through
    // its constraint, not its own type, and a capture of it has
    // to keep that: "|caps f| { f() }" inside a "FunMov"-constrained
    // generic consumes "f", whatever closure it is.
    const auto outer_sym = sm->CurrentScope->FindVarSymbol(cap->Val->To<IdentifierAst>());
    const auto indirect_type = outer_sym != nullptr ? outer_sym->IndirectFnType : nullptr;
    let->Stage7_AnalyseSemantics(sm, meta);

    // The closure declares its captures up front; no walk reaches
    // this "let".
    sm->CurrentScope->UnrecordLetBinding(*cap->Val->To<IdentifierAst>());

    // Apply the borrow to the symbol.
    const auto sym = sm->CurrentScope->FindVarSymbol(cap->Val->To<IdentifierAst>());
    if (indirect_type != nullptr) { sym->IndirectFnType = indirect_type; }
    sym->Kind = VariableKind::Capture;
    const auto conv = cap->Conv.get();
    sym->MemInfo->AstBorrowed = conv;
    sym->Type = sym->Type->WithConvention(AstClone(cap->Conv));
  }
}

auto spp::asts::ClosureExpressionCaptureGroupAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  // Any borrowed captures need pinning and marking as extended
  // borrows.
  const auto ass_sym = mem_utils::AssignmentTargetSymbol(
    *meta->CurrentLambdaOuterScope, *meta);

  // A closure made into a "ret" ("ret |caps &k| ..", or one an "async" call or a returned call keeps) leaves the
  // function with what it borrows: refused when the return type can keep it.
  auto const *const ret_target = mem_utils::IntoReturn(*meta) ? meta->AssignmentTarget.get() : nullptr;
  auto const *const ret_type = ret_target != nullptr and meta->EnclosingFnRetType != nullptr
    ? TypeRef::Of(*meta->EnclosingFnRetType, *meta->CurrentLambdaOuterScope).Symbol
    : nullptr;
  const auto leaves_fn = ret_type != nullptr and ret_type->CanHoldBorrows();

  // What holds the closure: whatever its value is assigned into, the closure itself or the result of a call it is
  // passed to. A result whose type cannot hold a borrow ("Str", "Res[S32, E]") is not keeping the closure; only the
  // call held it, while it ran ("call_loans").
  const auto holder_type = ass_sym != nullptr ? ass_sym->TypeRefIn(*meta->CurrentLambdaOuterScope).Symbol : nullptr;
  const auto holder_keeps = ass_sym != nullptr and (holder_type == nullptr or holder_type->CanHoldBorrows());
  auto &outer_loans = memory_state::LoansOf(*meta->CurrentLambdaOuterScope);
  for (auto const &cap : Captures) {
    // The closure's own copy of the capture is initialised here,
    // as a parameter is. A loop body is checked twice against the
    // same scopes, so without this the second pass would still see
    // whatever the body did to the copy on the first.
    const auto inner_sym = sm->CurrentScope->FindVarSymbol(cap->Val->To<IdentifierAst>());
    if (inner_sym != nullptr) {
      memory_state::StateOf(*sm->CurrentScope, *inner_sym).InitializedBy(*cap);
    }

    if (cap->Conv != nullptr) {
      RaiseIf<analyse::errors::SppMovingEscapingBorrowedMemoryError>(leaves_fn, ERR_ARGS(*cap, *ret_target));

      // Mark the borrow on the closure's own copy of the symbol.
      const auto cap_val = cap->Val->To<IdentifierAst>();
      const auto cap_sym = sm->CurrentScope->FindVarSymbol(cap_val);
      cap_sym->MemInfo->AstBorrowed = cap->Conv.get();

      // The closure object outlives the expression that created
      // it, so a borrowed capture escapes the frame in the same
      // way a borrow passed into a coroutine call does: it is a
      // loan held by the closure's holder, in the body the closure
      // is written in, so the captured value can't move whilst the
      // closure holds it, and the closure itself can't move either.
      const auto outer_cap_sym = meta->CurrentLambdaOuterScope->FindVarSymbol(cap_val);
      if (holder_keeps and outer_cap_sym != nullptr) {
        const auto is_mut = *cap->Conv == ConventionTag::MUT;
        const auto borrowed = regions::PlaceAtOf(*cap->Val, *meta->CurrentLambdaOuterScope);
        outer_loans.emplace_back(memory_state::Loan{
          .Borrowed = borrowed, .IsMut = is_mut, .Holder = ass_sym, .Pending = mem_utils::IsBeingDeclared(ass_sym, *meta)});
      }
    }
    else {
      // Mark the symbol from the outer context as moved, unless
      // the capture copies it, in which case no action needs to
      // be taken.
      const auto cap_sym = meta->CurrentLambdaOuterScope->FindVarSymbol(cap->Val->To<IdentifierAst>());
      const auto cap_type = cap_sym->TypeRefIn(*meta->CurrentLambdaOuterScope);
      const auto consumes = cap->ConsumesCapture(*meta->CurrentLambdaOuterScope);
      if (consumes) {
        memory_state::StateOf(*meta->CurrentLambdaOuterScope, *cap_sym).MovedBy(*cap);
      }

      // A holder of loans captured ("$0" an "async" call binds "v[0]" to) takes them into the closure, as a "let" it is
      // moved into does: the closure's holder holds them from here (a copy shares them).
      if (holder_keeps) {
        const auto pending = mem_utils::IsBeingDeclared(ass_sym, *meta);
        if (consumes) { memory_state::TransferLoans(outer_loans, *cap_sym, *ass_sym, pending); }
        else { memory_state::ShareLoans(outer_loans, *cap_sym, *ass_sym); }
      }

      // A closure dropped uncalled drops what it captured by value, which
      // nothing written calls, so its destructor may never have been
      // instantiated: without one a "Vec" would free its buffer without
      // dropping its elements.
      drop_utils::EnsureDropInstantiated(cap_type, *sm, meta, {}, cap.get());
    }
  }
}

auto spp::asts::ClosureExpressionCaptureGroupAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* {
  IMPORT_UTILS_AND_UID;
  // Build the variable bindings from the environment object.
  // This allows the body to remain unchanged as the variables
  // get loaded from the environment struct.
  const auto uid = "." + Uid();
  for (auto const &[i, capture] : Captures | genex::views::enumerate) {

    // For the capture x, mock "let x = env.x".
    const auto cap_val = capture->Val->To<IdentifierAst>();
    const auto cap_ty = capture->InferType(sm, meta);
    const auto cap_llvm_type = codegen::GetLlvmTypeOf(TypeRef::Of(*cap_ty, *sm->CurrentScope), ctx);

    // Create the alloca for the variable.
    const auto alloca = codegen::LlvmEntryAlloca(
      cap_llvm_type, "capture.alloca." + uid, ctx);

    const auto gep = ctx->Builder.CreateStructGEP(
      ctx->CurrentClosureType,
      AstAs<ClosureExpressionAst>(ctx->CurrentClosureScope->AstNode)->GetLlvmFn()->Target->getArg(0),
      codegen::ClosureEnvCaptureIndex(i));

    const auto load = ctx->Builder.CreateLoad(cap_llvm_type, gep, "capture.load." + uid);
    ctx->Builder.CreateStore(load, alloca);

    // Add the alloca to the current scope as a variable symbol.
    // Todo: Handle mutability properly.
    auto var_sym = MakeShared<VariableSymbol>(
      AstClone(cap_val), cap_ty, sm->CurrentScope, VariableKind::Capture);
    var_sym->LlvmInfo->Alloca = alloca;
    sm->CurrentScope->AddVarSymbol(std::move(var_sym));
  }
  return nullptr;
}

SPP_MOD_END
