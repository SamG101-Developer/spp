module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.postfix_expression_operator_keyword_res_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.convention_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.LlvmMaterialize;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_coros;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::PostfixExpressionOperatorKeywordResAst::PostfixExpressionOperatorKeywordResAst(
  decltype(TokDot) &&tok_dot,
  decltype(TokRes) &&tok_res,
  decltype(FnArgGroup) &&arg_group) :
  TokDot(std::move(tok_dot)),
  TokRes(std::move(tok_res)),
  FnArgGroup(std::move(arg_group)),
  _MappedFn(nullptr) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->FnArgGroup);
}

spp::asts::PostfixExpressionOperatorKeywordResAst::~PostfixExpressionOperatorKeywordResAst() = default;

auto spp::asts::PostfixExpressionOperatorKeywordResAst::PosStart() const -> std::size_t {
  // Use the "." token.
  return TokDot != nullptr ? TokDot->PosStart() : 0;
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::PosEnd() const -> std::size_t {
  // Use the argument group if it exists, otherwise use the "res" token.
  return FnArgGroup != nullptr ? FnArgGroup->PosEnd() : TokRes != nullptr ? TokRes->PosEnd() : 0;
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<PostfixExpressionOperatorKeywordResAst>(
    AstClone(TokDot),
    AstClone(TokRes),
    AstClone(FnArgGroup));
  ast->_MappedFn = _MappedFn;
  ast->_GenRef = _GenRef;
  return ast;
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW(".");
  SPP_STRING_APPEND_RAW("res");
  SPP_STRING_APPEND(FnArgGroup);
  SPP_STRING_END;
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Already analysed => return early.
  IMPORT_UTILS;
  if (_MappedFn != nullptr) { return; }

  // Check the left-hand-side is a generator type (for specific errors).
  const auto lhs = Lhs;
  const auto gen = marker_sups::FindGenSup(
    lhs->InferTypeRef(sm, meta), *sm.CurrentScope, *lhs, [&] { return lhs->InferType(sm, meta); },
    "resume expression");
  marker_sups::EnforceYieldTypeWithoutGenDone(gen, *sm.CurrentScope, *lhs, "resume expression");
  _GenRef = MakeShared<TypeRef>(gen);

  // Check the argument (send value) is valid, by passing it into the ".send" function call.
  _MappedFn = analyse::utils::operator_desugaring::MapToMethodCall(
    *this, *Lhs, PosStart(), "send", std::move(FnArgGroup), sm, meta, true);
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // The generator, when it is a named one. A borrow yielded by an
  // unnamed one cannot be resumed past, as nothing names it again.
  auto const *const lhs_name = Lhs->To<IdentifierAst>();
  auto *const gen_sym = lhs_name != nullptr ? sm.CurrentScope->FindVarSymbolOutermost(*lhs_name).first : nullptr;

  // Resuming the generator ends every borrow it yielded before:
  // a borrow into its frame ("gen &a" of a local) is left
  // pointing at whatever the frame does next, and two live "&mut"
  // borrows of one element would alias. Using one afterwards reads
  // as using memory moved by this resume. Each is a loan on the
  // generator, held by the binding it went to (a name rebound
  // since is a new symbol, holding nothing). The binding is moved,
  // so it holds nothing at all: the loans the yield reached through
  // the generator ("gen &self.s") end with it.
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  if (gen_sym != nullptr) {
    auto ended = Vec<analyse::scopes::VariableSymbol*>();
    for (auto const &loan : loans) {
      if (loan.Yielded and memory_state::RootOf(loan) == gen_sym and not genex::contains(ended, loan.Holder)) {
        ended.emplace_back(loan.Holder);
      }
    }
    for (auto *const holder : ended) {
      memory_state::StateOf(*sm.CurrentScope, *holder).MovedBy(*this);
      memory_state::ReleaseLoans(loans, *holder);
    }
  }

  // Forward the memory check to the mapped function, which will check the arguments, and the function call.
  _MappedFn->Stage8_CheckMemory(sm, meta);

  // A borrow this resume yields, bound to a name, is a loan on the
  // generator until its next resume, drop or move: it may point
  // into the generator's frame. It may point into what the
  // generator borrows too ("gen &self.s"), so it holds those loans
  // as well: moving the owner is refused while it is used. Only what the yield
  // went to holds one: a borrow, or a binding that can hold this resume's own
  // result ("&Str or GenDone" from a "Gen", or a wider variant of it). A target
  // still set around this "res" that cannot ("f(&mut g.res().a, x)", whose
  // result is "x") holds nothing of it.
  const auto holder = gen_sym != nullptr ? mem_utils::AssignmentTargetSymbol(*sm.CurrentScope, meta) : nullptr;
  const auto takes_result = [&] {
    const auto result = InferTypeRef(sm, meta).WithoutConvention();
    return result.Id != nullptr and type_compare::Assignable(
      holder->TypeRefIn(*sm.CurrentScope).WithoutConvention(), result, *sm.CurrentScope, *sm.CurrentScope);
  };
  if (holder != nullptr and (holder->IsBorrow() or takes_result())) {
    if (const auto yield_ref = marker_sups::GenYieldOf(*_GenRef); yield_ref.IsBorrowed()) {
      // The yield is reached through the generator, an opaque step into it.
      auto yielded = regions::PlaceAtOf(*Lhs, *sm.CurrentScope);
      if (yielded.Of.has_value()) { yielded.Of->Steps.push_back(regions::ResStep()); }
      memory_state::Lend(loans, memory_state::Loan{
        .Borrowed = std::move(yielded), .IsMut = yield_ref.Conv == ConventionTag::MUT,
        .Holder = holder, .Yielded = true, .Pending = mem_utils::IsBeingDeclared(FromPtr(holder), meta)});
    }
  }
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;
  // The generator's storage. The left-hand-side is not
  // necessarily a bare identifier - it can be a field, an
  // element, or a temporary - so it is resolved to an address
  // rather than to a symbol.
  const auto llvm_generator_addr = codegen::LlvmAddrOf(*Lhs, sm, meta, ctx);

  // The handle is read from the generator's storage at every "res": it lowers to the handle itself ("Gen", "GenOnce",
  // a plain pointer, so the storage holds it directly) or carries it in its first field (a class superimposing one).
  // Read here, it dominates the use wherever the generator was made: in this function, in a "case" branch before the
  // merge, or by a caller ("loop item in self", a generator taken as "self").
  const auto lhs_ref = Lhs->InferTypeRef(sm, meta);
  const auto lhs_type_sym = lhs_ref.Symbol;
  if (lhs_type_sym == nullptr or lhs_type_sym->LlvmInfo->LlvmType == nullptr) {
    Ice(*this, *sm.CurrentScope, "a resumed generator-typed value has no layout, so no coroutine handle to resume");
  }
  const auto llvm_handle_ptr = type_predicates::IsTypeGenerator(lhs_ref.WithoutConvention(), *sm.CurrentScope)
    ? llvm_generator_addr
    : codegen::EmitPartPtr(
      lhs_type_sym->LlvmInfo->LlvmType, *lhs_type_sym->LlvmInfo, llvm_generator_addr, 0, false, "gen.handle.slot",
      ctx);
  const auto llvm_handle = ctx.Builder.CreateLoad(ctx.Builder.getPtrTy(), llvm_handle_ptr, "gen.handle");

  // The argument (if any) is sent. The receiver is an argument of the mapped
  // ".send()" call too, and is not one of these.
  const auto mapped_call = _MappedFn->Op->As<PostfixExpressionOperatorFunctionCallAst>();
  const auto &args_group = mapped_call->FnArgGroup;
  const auto send_arg = genex::find_if(
    args_group->Args, [mapped_call](auto const &x) { return not mapped_call->IsReceiverArg(*x); });
  const auto send_value = [&] {
    return codegen::CoerceToSlot(
      (*send_arg)->Stage11_CodeGen(sm, meta, ctx), marker_sups::GenSendOf(*_GenRef, *sm.CurrentScope),
      (*send_arg)->InferTypeRef(sm, meta), sm, "gen.send.coerce", ctx);
  };
  // A "GenOnce" has no finished case, so what it resumes to is its yield.
  const auto res_ref = marker_sups::IsGenOnce(*_GenRef, *sm.CurrentScope)
    ? marker_sups::GenYieldOf(*_GenRef)
    : InferTypeRef(sm, meta);
  return codegen::EmitGenResume(
    llvm_handle, *_GenRef, res_ref,
    send_arg != args_group->Args.end() ? Opt<FuncRef<llvm::Value*()>>(send_value) : Nullopt, *this, sm, ctx);
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // The "Yield" argument of what the mapped ".send()"
  // returns ("InferType").
  return _MappedFn->InferTypeRef(sm, meta).Symbol->TypeArgRef("Yield");
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::ReadExpr(
  ExprSubst const &sub) const -> Unique<PostfixExpressionOperatorAst> {
  // The potential resume arguments are expressions.
  auto fn_arg_group = AstClone(FnArgGroup);
  for (auto const &fn_arg : fn_arg_group->Args) {
    fn_arg->Val = AstClone(fn_arg->Val->ReadExpr(sub));
  }

  return MakeUnique<PostfixExpressionOperatorKeywordResAst>(
    AstClone(TokDot), AstClone(TokRes), std::move(fn_arg_group));
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::IsAllowedInDefault() const -> bool {
  // Resumes a generator the way a call runs a function,
  // so nothing leaves the code it is in. Should be safe
  // although I can't see where this would even be used.
  return true;
}

auto spp::asts::PostfixExpressionOperatorKeywordResAst::WalksOperand() const -> bool {
  // Checked through "send", over the operand.
  return true;
}

SPP_MOD_END
