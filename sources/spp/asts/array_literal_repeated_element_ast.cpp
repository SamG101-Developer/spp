module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.array_literal_repeated_element_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_predicates;
import spp.asts.convention_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.literal_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.uid;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::ArrayLiteralRepeatedElementAst::ArrayLiteralRepeatedElementAst(
  decltype(TokL) &&tok_l,
  decltype(Elem) &&elem,
  decltype(TokSemicolon) &&tok_semicolon,
  decltype(Size) &&size,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Elem(std::move(elem)),
  TokSemicolon(std::move(tok_semicolon)),
  Size(std::move(size)),
  TokR(std::move(tok_r)) {
  // Default the three tokens.
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokL, SppTokenType::TK_LEFT_SQUARE_BRACKET, "[");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokSemicolon, SppTokenType::TK_SEMICOLON, ";");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokR, SppTokenType::TK_RIGHT_SQUARE_BRACKET, "]");
}

spp::asts::ArrayLiteralRepeatedElementAst::~ArrayLiteralRepeatedElementAst()
= default;

auto
spp::asts::ArrayLiteralRepeatedElementAst::EqualsArrayLiteralRepeatedElement(
  ArrayLiteralRepeatedElementAst const &other) const -> Ordering {
  // Equality based off the element and size.
  return *Elem == *other.Elem and *Size == *other.Size
    ? Ordering::equal
    : Ordering::less;
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsArrayLiteralRepeatedElement(*this);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::PosStart() const -> std::size_t {
  // Use the "[" token.
  return TokL != nullptr ? TokL->PosStart() : Elem->PosStart();
}

auto spp::asts::ArrayLiteralRepeatedElementAst::PosEnd() const -> std::size_t {
  // Use the "]" token.
  return TokR != nullptr ? TokR->PosEnd() : Size->PosEnd();
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Clone() const -> Unique<Ast> {
  auto ast = MakeUnique<ArrayLiteralRepeatedElementAst>(
    AstClone(TokL),
    AstClone(Elem),
    AstClone(TokSemicolon),
    AstClone(Size),
    AstClone(TokR));
  ast->_SizeScope = _SizeScope;
  ast->_AnalysedSize = AstClone(_AnalysedSize);
  ast->_ArrayType = _ArrayType;
  return ast;
}

auto spp::asts::ArrayLiteralRepeatedElementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_APPEND(Elem);
  SPP_STRING_APPEND(TokSemicolon).append(" ");
  SPP_STRING_APPEND(Size);
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::ArrayLiteralRepeatedElementAst::SkipSizeScope(
  ScopeManager *sm) const -> void {
  if (_SizeScope == nullptr) { return; }
  sm->MoveToNextScope();
  SPP_ASSERT(sm->CurrentScope == _SizeScope);
  sm->SkipSubtree(sm->CurrentScope);
  sm->MoveOutOfCurrentScope();
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  using generate::common_types::ArrayType;

  // What a clone carried over is this analysis's to remake.
  _SizeScope = nullptr;
  _AnalysedSize = nullptr;
  _ArrayType = nullptr;

  // Analyse the repeated element.
  Elem->Stage7_AnalyseSemantics(sm, meta);
  common_errors::RequirePrimary(*Elem, *sm);
  const auto elem_type = Elem->InferType(sm, meta);
  const auto elem_type_sym = Elem->InferTypeRef(sm, meta).Symbol;

  // Ensure the element type is copyable, so that is can be repeated in the
  // array.
  RaiseIf<SppNonCopyableTypeError>(
    not elem_type_sym->IsCopyable(),
    ERR_ARGS(*this, *Elem, *elem_type));

  // Ensure the element's type is not a borrow type, as array elements cannot be
  // borrows.
  common_errors::RequireNotBorrowed(
    *elem_type, *Elem, "repeated array element type", *sm);

  // A literal size is the array's size as it is.
  if (Size->To<LiteralAst>() != nullptr) {
    Size->Stage7_AnalyseSemantics(sm, meta);
    _ArrayType = ArrayType(TokL->PosStart(), AstCloneShared(elem_type), AstClone(Size));
    _ArrayType->Stage7_AnalyseSemantics(sm, meta);
    return;
  }

  // Anything else is analysed on a copy, in a scope of its own ("_SizeScope"),
  // leaving "Size" as written.
  auto scope_name = analyse::scopes::ScopeBlockName::FromParts(
    "array-size", {}, Size->PosStart());
  sm->CreateAndMoveIntoNewScope(std::move(scope_name), this);
  _SizeScope = sm->CurrentScope;
  _AnalysedSize = AstClone(Size);

  {
    const auto _meta_guard = MetaGuard(meta);
    meta->ReturnTypeOverloadResolverType = nullptr;
    meta->ClearAssignmentTarget();
    _AnalysedSize->Stage7_AnalyseSemantics(sm, meta);
  }
  common_errors::RequirePrimary(*_AnalysedSize, *sm);

  // In a template, the size may depend on a generic that has no value yet
  // ("n + 1_uz", or a "case" reading "n"), so it is not evaluated, it is kept
  // as written, as a comp generic argument is, and each instantiation folds its
  // own clone.
  // It must still be a comp-time expression: a runtime name ("i" of a loop)
  // is E3 here as it is outside a template, not an unknown comp name (E26)
  // once it is written into the array type.
  if (sm->CurrentScope->IsInTemplate()) {
    RaiseIf<SppCompTimeConstantError>(
      analyse::utils::type_predicates::AnyCompPart(*_AnalysedSize, [&](IdentifierAst const &name) {
        auto const *const var = sm->CurrentScope->FindVarSymbol(&name);
        return var != nullptr and not var->IsCompTime();
      }),
      ERR_ARGS(*_AnalysedSize));
    _ArrayType =ArrayType(TokL->PosStart(), AstCloneShared(elem_type), AstClone(Size));
    _ArrayType->Stage7_AnalyseSemantics(sm, meta);
    sm->MoveOutOfCurrentScope();
    return;
  }

  // Otherwise, the size must be a constant: it is folded with its own walk over
  // the size's scope, as a "cmp" statement's value is, and becomes the literal
  // it folds to.
  // Cleared first, so a size that folds to nothing is reported rather than taking an earlier result.
  sm->MoveOutOfCurrentScope();
  Size = analyse::utils::comp_generics::EvaluateIn(*_AnalysedSize, _SizeScope, sm, meta);
  RaiseIf<SppCompTimeConstantError>(Size == nullptr, ERR_ARGS(*_AnalysedSize));

  _ArrayType = ArrayType(
    TokL->PosStart(), AstCloneShared(elem_type), AstClone(Size));
  _ArrayType->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;

  // Check the memory of the repeated element (is it initialized
  // etc).
  Elem->Stage8_CheckMemory(sm, meta);
  mem_utils::ValidateSymbolMemory(
    *Elem, *TokSemicolon, *sm, meta, {.MarkMoves = false});

  // The analysed size is checked in its own scope, like any
  // analysed expression; it is a comp-time value, so it is only
  // read, never moved. Whatever else is in that scope (a
  // template's type analysis) is then skipped.
  if (_SizeScope != nullptr) {
    sm->MoveToNextScope();
    SPP_ASSERT(sm->CurrentScope == _SizeScope);
    _AnalysedSize->Stage8_CheckMemory(sm, meta);
    mem_utils::ValidateSymbolMemory(
      *_AnalysedSize, *TokSemicolon, *sm, meta, {.MarkMoves = false});
    sm->SkipSubtree(sm->CurrentScope);
    sm->MoveOutOfCurrentScope();
  }
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* {
  IMPORT_UTILS_AND_UID;

  // The length, from the generic comp arg (always resolved by now), and the
  // element, generated once and repeated into every slot. The array lowers to
  // the llvm "[T x n]" type.
  const auto n = Size->As<IntegerLiteralAst>()->CppVal<std::uint64_t>();
  const auto llvm_elem = Elem->Stage11_CodeGen(sm, meta, ctx);
  SPP_ASSERT(llvm_elem != nullptr);
  SkipSizeScope(sm);
  const auto llvm_arr_ty = llvm::ArrayType::get(llvm_elem->getType(), n);

  // A constant element repeated is a constant array (always, in a constant
  // context), produced as a value: no stack slot, per-slot GEP and store, or
  // load.
  if (const auto llvm_const = llvm::dyn_cast<llvm::Constant>(llvm_elem); llvm_const != nullptr) {
    return llvm::ConstantArray::get(llvm_arr_ty, Vec<llvm::Constant*>(n, llvm_const));
  }
  SPP_ASSERT(not ctx->InConstantContext);

  // Otherwise the array is built in a stack slot of the enclosing function,
  // the element stored into every slot, and loaded back out: a few slots one
  // by one, more by a loop.
  const auto uid = "." + Uid();
  const auto llvm_arr_alloc = codegen::LlvmEntryAlloca(llvm_arr_ty, "array.repeated.alloca" + uid, ctx);
  constexpr auto unrolled = 16uz;
  if (n <= unrolled) { _SmallBuild(llvm_elem, llvm_arr_ty, llvm_arr_alloc, n, ctx); }
  else { _LargeBuild(llvm_elem, llvm_arr_ty, llvm_arr_alloc, n, uid, ctx); }
  return ctx->Builder.CreateLoad(llvm_arr_ty, llvm_arr_alloc, "array.repeated.result" + uid);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::_SmallBuild(
  llvm::Value *llvm_elem, llvm::ArrayType *llvm_arr_ty, llvm::Value *llvm_arr, const std::size_t n,
  codegen::LlvmCtx *ctx) -> void {
  const auto i64 = llvm::Type::getInt64Ty(*ctx->Context);
  const auto i0 = llvm::ConstantInt::get(i64, 0);
  for (auto i = 0uz; i < n; ++i) {
    const auto i1 = llvm::ConstantInt::get(i64, i);
    ctx->Builder.CreateStore(llvm_elem, ctx->Builder.CreateInBoundsGEP(llvm_arr_ty, llvm_arr, {i0, i1}));
  }
}

auto spp::asts::ArrayLiteralRepeatedElementAst::_LargeBuild(
  llvm::Value *llvm_elem, llvm::ArrayType *llvm_arr_ty, llvm::Value *llvm_arr, const std::size_t n,
  Str const &uid, codegen::LlvmCtx *ctx) -> void {
  const auto i64 = llvm::Type::getInt64Ty(*ctx->Context);
  const auto i0 = llvm::ConstantInt::get(i64, 0);
  const auto llvm_fn = ctx->Builder.GetInsertBlock()->getParent();
  const auto before = ctx->Builder.GetInsertBlock();
  const auto loop_bb = llvm::BasicBlock::Create(*ctx->Context, "array.repeated.loop" + uid, llvm_fn);
  const auto done_bb = llvm::BasicBlock::Create(*ctx->Context, "array.repeated.done" + uid, llvm_fn);
  ctx->Builder.CreateBr(loop_bb);

  // One slot per pass: the index runs from 0 up to "n".
  ctx->Builder.SetInsertPoint(loop_bb);
  const auto index = ctx->Builder.CreatePHI(i64, 2, "array.repeated.index" + uid);
  index->addIncoming(i0, before);
  ctx->Builder.CreateStore(llvm_elem, ctx->Builder.CreateInBoundsGEP(llvm_arr_ty, llvm_arr, {i0, index}));
  const auto next = ctx->Builder.CreateAdd(index, llvm::ConstantInt::get(i64, 1), "array.repeated.next" + uid, true, true);
  index->addIncoming(next, loop_bb);
  ctx->Builder.CreateCondBr(ctx->Builder.CreateICmpULT(next, llvm::ConstantInt::get(i64, n)), loop_bb, done_bb);
  ctx->Builder.SetInsertPoint(done_bb);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Convert the inner element to a compile-time value. It is only read, as an
  // explicit array literal's elements are.
  Elem->EvaluateCompTime(sm, meta);
  SkipSizeScope(sm);

  // Wrap the compile-time array value.
  meta->CompTimeResult = MakeUnique<ArrayLiteralRepeatedElementAst>(
    nullptr, std::move(meta->CompTimeResult), nullptr, AstClone(Size), nullptr);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::InferType(
  ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> {
  using generate::common_types::ArrayType;

  // The type built in stage 7 (see "_ArrayType"). Only a literal not yet
  // analysed has none, and one is built for it as it is.
  if (_ArrayType != nullptr) { return _ArrayType; }
  auto array_type = ArrayType(TokL->PosStart(), Elem->InferType(sm, meta), AstClone(Size));
  array_type->Stage7_AnalyseSemantics(sm, meta);
  return array_type;
}

auto spp::asts::ArrayLiteralRepeatedElementAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *meta) -> TypeRef {
  // The array type is built as syntax ("Arr[T, n]"); resolved where it is read.
  const auto type = InferType(sm, meta);
  return type != nullptr ? TypeRef::Of(*type, *sm->CurrentScope) : TypeRef();
}

auto spp::asts::ArrayLiteralRepeatedElementAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  // Both the repeated element and the count are expressions; the count is the
  // one that names a comp parameter.
  return MakeShared<ArrayLiteralRepeatedElementAst>(
    AstClone(TokL),
    AstClone(Elem->ReadExpr(sub)),
    AstClone(TokSemicolon),
    AstClone(Size->ReadExpr(sub)),
    AstClone(TokR));
}

auto spp::asts::ArrayLiteralRepeatedElementAst::IsAllowedInDefault() const -> bool {
  // Check against the element and size values as they might carry non-
  // defaultable values (particularly the element).
  return
    (Elem == nullptr or Elem->IsAllowedInDefault()) and
    (Size == nullptr or Size->IsAllowedInDefault());
}

SPP_MOD_END
