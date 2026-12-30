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
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.array_literal_explicit_elements_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.literal_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.asts.utils.comp_value;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_coerce;
import spp.lex.tokens;
import spp.utils.ice;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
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
  Shared<ExpressionAst> size,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Elem(std::move(elem)),
  TokSemicolon(std::move(tok_semicolon)),
  Size(std::move(size)),
  TokR(std::move(tok_r)) {
  // Default the three tokens, where they would have been written.
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokL, SppTokenType::TK_LEFT_SQUARE_BRACKET, "[", Elem->PosStart());
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokSemicolon, SppTokenType::TK_SEMICOLON, ";", Elem->PosEnd());
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokR, SppTokenType::TK_RIGHT_SQUARE_BRACKET, "]", Size.Written->PosEnd());
}

spp::asts::ArrayLiteralRepeatedElementAst::~ArrayLiteralRepeatedElementAst()
= default;

auto
spp::asts::ArrayLiteralRepeatedElementAst::EqualsArrayLiteralRepeatedElement(
  ArrayLiteralRepeatedElementAst const &other) const -> Ordering {
  // Equality based off the element and size.
  return *Elem == *other.Elem and *Size.Get() == *other.Size.Get()
    ? Ordering::equal
    : Ordering::less;
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsArrayLiteralRepeatedElement(*this);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::PosStart() const -> std::size_t {
  // Use the "[" token (always set: the constructor defaults it).
  return TokL->PosStart();
}

auto spp::asts::ArrayLiteralRepeatedElementAst::PosEnd() const -> std::size_t {
  // Use the "]" token (always set: the constructor defaults it).
  return TokR->PosEnd();
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast, and the array type analysis made.
  auto ast = MakeUnique<ArrayLiteralRepeatedElementAst>(
    AstClone(TokL),
    AstClone(Elem),
    AstClone(TokSemicolon),
    Size.Written,
    AstClone(TokR));
  ast->Size = Size.Clone();
  ast->_Type = _Type;
  return ast;
}

auto spp::asts::ArrayLiteralRepeatedElementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_APPEND(Elem);
  SPP_STRING_APPEND(TokSemicolon).append(" ");
  SPP_STRING_APPEND(Size.Get());
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Analyse the repeated element, against the element type of the array the
  // literal goes into, where that is known.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.AssignmentTargetType = _ArraySlotType(sm, meta);
    Elem->Analyse(sm, meta);
  }
  common_errors::RequirePrimary(*Elem, sm);
  const auto elem_type = Elem->InferType(sm, meta);
  const auto elem_type_sym = Elem->InferTypeRef(sm, meta).Symbol;

  // Ensure the element type is copyable, so that it can be repeated in the
  // array.
  RaiseIf<SppNonCopyableTypeError>(
    not elem_type_sym->IsCopyable(),
    ERR_ARGS(*this, *Elem, *elem_type));

  // Ensure the element's type is not a borrow type, as array elements cannot be
  // borrows.
  common_errors::RequireNotBorrowed(
    *elem_type, *Elem, "repeated array element type", sm);

  // A literal size is the array's size as it is.
  if (Size.Written->To<LiteralAst>() != nullptr) {
    Size.Written->Analyse(sm, meta);
    _SettleSize(*elem_type, AstClone(Size.Written), sm, meta);
    return;
  }

  // Anything else is analysed in a scope of its own. The type of a
  // template's array keeps the size as it is written here.
  auto written = AstClone(Size.Written);
  auto scope_name = analyse::scopes::ScopeBlockName::FromParts(
    "array-size", {}, Size.Written->PosStart());
  const auto _scope_guard = sm.Open(std::move(scope_name), *this);

  {
    const auto _meta_guard = MetaGuard(meta);
    meta.ReturnTypeOverloadResolverType = nullptr;
    meta.ClearAssignmentTarget();
    Size.Written->Analyse(sm, meta);
  }
  common_errors::RequirePrimary(*Size.Written, sm);

  // In a template, the size may depend on a generic that has no value yet
  // ("n + 1_uz", or a "case" reading "n"), so it is not evaluated, it is kept
  // as written, as a comp generic argument is, and each instantiation folds its
  // own clone.
  // It must still be a comp-time expression: a runtime name ("i" of a loop)
  // is E3 here as it is outside a template, not an unknown comp name (E26)
  // once it is written into the array type.
  if (sm.CurrentScope->IsInTemplate()) {
    RaiseIf<SppCompTimeConstantError>(
      type_predicates::AnyCompPart(*Size.Written, [&](IdentifierAst const &name) {
        const auto var = sm.CurrentScope->FindVarSymbol(name);
        return var != nullptr and not var->IsCompTime();
      }),
      ERR_ARGS(*Size.Written));
    _SettleSize(*elem_type, std::move(written), sm, meta);
    return;
  }

  // Otherwise, the size must be a constant: it is folded, as a "cmp"
  // statement's value is, and the type has the literal it folds to.
  auto folded = comp_generics::EvaluateIn(*Size.Written, *sm.CurrentScope, sm, meta);
  RaiseIf<SppCompTimeConstantError>(folded == nullptr, ERR_ARGS(*Size.Written));
  _SettleSize(*elem_type, std::move(folded), sm, meta);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::_SettleSize(
  TypeAst const &elem_type, Unique<ExpressionAst> size,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // The type's own argument is read back, as analysing the type stamps the
  // generics it names.
  _Type = _BuildArrayType(elem_type, std::move(size), sm, meta);
  Size.Settle(_Type->LastTypePart()->GnArgGroup->GetCompArgs().front()->CompVal.Get());
}

auto spp::asts::ArrayLiteralRepeatedElementAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  ElementsLiteralAst::CheckMemory(sm, meta);

  // The size is checked in its own scope, like any analysed
  // expression; it is a comp-time value, so it is only read, never
  // moved.
  if (Size.Written->To<LiteralAst>() != nullptr) { return; }
  const auto _scope_guard = sm.Enter(*this);
  Size.Written->CheckMemory(sm, meta);
  mem_utils::ValidateSymbolMemory(
    *Size.Written, *TokSemicolon, sm, meta, {.MarkMoves = false});
}

auto spp::asts::ArrayLiteralRepeatedElementAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;

  // The length, from the generic comp arg (always resolved by now), and the
  // element, generated once, coerced into the array's element type, and
  // repeated into every slot. The array lowers to the llvm "[T x n]" type.
  const auto n = Count();
  const auto llvm_elem = codegen::CoerceToSlot(
    Elem->CodeGen(sm, meta, ctx), InferTypeRef(sm, meta).Symbol->TypeArgRef("T"),
    Elem->InferTypeRef(sm, meta), sm, "array.repeated.elem", ctx);
  SPP_ASSERT(llvm_elem != nullptr);
  const auto llvm_arr_ty = llvm::ArrayType::get(llvm_elem->getType(), n);

  // A constant element repeated is a constant array (always, in a constant
  // context), produced as a value: no stack slot, per-slot GEP and store, or
  // load.
  const auto llvm_const = llvm::dyn_cast<llvm::Constant>(llvm_elem);
  if (llvm_const != nullptr) {
    return llvm::ConstantArray::get(
      llvm_arr_ty, Vec<llvm::Constant*>(n, llvm_const));
  }
  SPP_ASSERT(not ctx.InConstantContext);

  // Otherwise the array is built in a stack slot of the enclosing function,
  // the element stored into every slot, and loaded back out: a few slots one
  // by one, more by a loop.
  const auto llvm_arr_alloc = codegen::LlvmEntryAlloca(
    llvm_arr_ty, "array.repeated.alloca", ctx);

  constexpr auto unrolled = 16uz;
  if (n <= unrolled) { _SmallBuild(llvm_elem, llvm_arr_ty, llvm_arr_alloc, n, ctx); }
  else { _LargeBuild(llvm_elem, llvm_arr_ty, llvm_arr_alloc, n, ctx); }
  return ctx.Builder.CreateLoad(
    llvm_arr_ty, llvm_arr_alloc, "array.repeated.result");
}

auto spp::asts::ArrayLiteralRepeatedElementAst::_SmallBuild(
  llvm::Value *llvm_elem, llvm::ArrayType *llvm_arr_ty, llvm::Value *llvm_arr,
  const std::size_t n, LlvmCtx &ctx) -> void {
  const auto i64 = llvm::Type::getInt64Ty(*ctx.Context);
  const auto i0 = llvm::ConstantInt::get(i64, 0);
  for (auto i = 0uz; i < n; ++i) {
    const auto i1 = llvm::ConstantInt::get(i64, i);
    ctx.Builder.CreateStore(
      llvm_elem, ctx.Builder.CreateInBoundsGEP(
        llvm_arr_ty, llvm_arr, {i0, i1}, "array.repeated.slot"));
  }
}

auto spp::asts::ArrayLiteralRepeatedElementAst::_LargeBuild(
  llvm::Value *llvm_elem, llvm::ArrayType *llvm_arr_ty, llvm::Value *llvm_arr,
  const std::size_t n, LlvmCtx &ctx) -> void {
  const auto i64 = llvm::Type::getInt64Ty(*ctx.Context);
  const auto i0 = llvm::ConstantInt::get(i64, 0);
  const auto i1 = llvm::ConstantInt::get(i64, 1);
  const auto i = llvm::ConstantInt::get(i64, n);
  const auto llvm_fn = ctx.Builder.GetInsertBlock()->getParent();
  const auto before = ctx.Builder.GetInsertBlock();

  const auto loop_bb = llvm::BasicBlock::Create(
    *ctx.Context, "array.repeated.loop", llvm_fn);
  const auto done_bb = llvm::BasicBlock::Create(
    *ctx.Context, "array.repeated.done", llvm_fn);
  ctx.Builder.CreateBr(loop_bb);

  // One slot per pass: the index runs from 0 up to "n".
  ctx.Builder.SetInsertPoint(loop_bb);
  const auto index = ctx.Builder.CreatePHI(
    i64, 2, "array.repeated.index");
  const auto llvm_slot = ctx.Builder.CreateInBoundsGEP(
    llvm_arr_ty, llvm_arr, {i0, index}, "array.repeated.slot");

  index->addIncoming(i0, before);
  ctx.Builder.CreateStore(llvm_elem, llvm_slot);

  const auto next = ctx.Builder.CreateAdd(
    index, i1, "array.repeated.next", true, true);

  index->addIncoming(next, loop_bb);
  ctx.Builder.CreateCondBr(
    ctx.Builder.CreateICmpULT(next, i, "array.repeated.more"), loop_bb, done_bb);
  ctx.Builder.SetInsertPoint(done_bb);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::QueryCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Convert the inner element to a compile-time value. It is only read, as an
  // explicit array literal's elements are.
  Elem->QueryCompTime(sm, meta);
  SPP_ASSERT(meta.CompTimeResult != nullptr);
  auto elem = std::move(meta.CompTimeResult);

  // In a template's body the size is as written, so what it is for the call
  // being evaluated is worked out here.
  auto size = AstClone(Size.Get());
  if (size->To<IntegerLiteralAst>() == nullptr) {
    const auto _scope_guard = sm.Enter(*this);
    Size.Written->QueryCompTime(sm, meta);
    size = std::move(meta.CompTimeResult);
  }

  // Wrap the compile-time array value. It keeps the type analysis settled on.
  auto result = MakeUnique<ArrayLiteralRepeatedElementAst>(
    nullptr, std::move(elem), nullptr, std::move(size), nullptr);
  result->_Type = analyse::utils::type_resolution::ReadCompTimeType(_Type, sm, meta);
  meta.CompTimeResult = std::move(result);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Elements() const -> Vec<ExpressionAst*> {
  return {Elem.get()};
}

auto spp::asts::ArrayLiteralRepeatedElementAst::Count() const -> std::size_t {
  return Size.Get()->As<IntegerLiteralAst>()->CppVal<std::size_t>();
}

auto spp::asts::ArrayLiteralRepeatedElementAst::WrittenOut() const -> Unique<ArrayLiteralExplicitElementsAst> {
  auto elems = Vec<Unique<ExpressionAst>>(Count());
  for (auto &elem : elems) { elem = AstClone(Elem); }
  auto out = MakeUnique<ArrayLiteralExplicitElementsAst>(nullptr, std::move(elems), nullptr);
  out->SettleType(_Type);
  return out;
}

auto spp::asts::ArrayLiteralRepeatedElementAst::_BuildType(
  ScopeManager &sm, CompilerMetaData &meta) const -> Shared<TypeAst> {
  return _BuildArrayType(
    *Elem->InferType(sm, meta), AstClone(Size.Get()), sm, meta);
}

auto spp::asts::ArrayLiteralRepeatedElementAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  // Both the repeated element and the count are expressions; the count is the
  // one that names a comp parameter.
  return MakeShared<ArrayLiteralRepeatedElementAst>(
    AstClone(TokL),
    AstClone(Elem->ReadExpr(sub)),
    AstClone(TokSemicolon),
    AstClone(Size.Get()->ReadExpr(sub)),
    AstClone(TokR));
}

SPP_MOD_END
