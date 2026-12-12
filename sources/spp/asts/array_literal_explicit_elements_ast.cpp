module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.array_literal_explicit_elements_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.integer_literal_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_aggregate;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.uid;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
/// [CHECKED]
spp::asts::ArrayLiteralExplicitElementsAst::ArrayLiteralExplicitElementsAst(
  decltype(TokL) &&tok_l,
  decltype(Elems) &&elements,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Elems(std::move(elements)),
  TokR(std::move(tok_r)) {
  // Default the two tokens, where they would have been written.
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokL, SppTokenType::TK_LEFT_SQUARE_BRACKET, "[",
    Elems.empty() ? 0 : Elems.front()->PosStart());
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokR, SppTokenType::TK_RIGHT_SQUARE_BRACKET, "]",
    Elems.empty() ? 0 : Elems.back()->PosEnd());
}

/// [CHECKED]
spp::asts::ArrayLiteralExplicitElementsAst::~ArrayLiteralExplicitElementsAst()
= default;

/// [CHECKED]
auto
spp::asts::ArrayLiteralExplicitElementsAst::EqualsArrayLiteralExplicitElements(
  ArrayLiteralExplicitElementsAst const &other) const -> Ordering {
  // If two explicit array asts don't have the same size, they cannot be equal.
  // Short-circuit on element comparisons that'd read out-of-bounds.
  if (Elems.size() != other.Elems.size()) { return Ordering::less; }

  // Ensure each element of the two array literals are equal.
  if (genex::all_of(
    genex::views::zip(Elems | genex::views::ptr, other.Elems | genex::views::ptr),
    [](auto const &pair) { return *spp::get<0>(pair) == *spp::get<1>(pair); })) {
    return Ordering::equal;
  }
  return Ordering::less;
}

/// [CHECKED]
auto spp::asts::ArrayLiteralExplicitElementsAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsArrayLiteralExplicitElements(*this);
}

/// [CHECKED]
auto
spp::asts::ArrayLiteralExplicitElementsAst::PosStart() const -> std::size_t {
  // Use the "[" token (always set: the constructor defaults it).
  return TokL->PosStart();
}

/// [CHECKED]
auto spp::asts::ArrayLiteralExplicitElementsAst::PosEnd() const -> std::size_t {
  // Use the "]" token (always set: the constructor defaults it).
  return TokR->PosEnd();
}

/// [CHECKED]
auto spp::asts::ArrayLiteralExplicitElementsAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast, and the type stage 7 settled on.
  auto ast = MakeUnique<ArrayLiteralExplicitElementsAst>(
    AstClone(TokL),
    AstCloneVec(Elems),
    AstClone(TokR));
  ast->_InferredType = _InferredType;
  return ast;
}

auto spp::asts::ArrayLiteralExplicitElementsAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_EXTEND(Elems, ", ");
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

/// [CHECKED]
auto spp::asts::ArrayLiteralExplicitElementsAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;

  // Analyse each element, and require it to be a value: not a token, and not a
  // type unless it is a "!zero_type" ("[GlobalAlloc, GlobalAlloc]").
  for (auto const &elem : Elems) {
    elem->Stage7_AnalyseSemantics(sm, meta);
    common_errors::RequirePrimary(*elem, *sm);
  }

  // Determine the "correct type" that all elements will be compared against; a
  // pre-defined array type could have been given, allowing a variant element
  // type to be used; otherwise just use the 0th element. Do an array type check
  // as the type->value check happens after value analysis.
  const auto z_elem = Elems[0].get();
  const auto from_target = meta->AssignmentTargetType != nullptr and
    type_predicates::IsTypeArray(
      TypeRef::ForKindCheck(*meta->AssignmentTargetType, *sm->CurrentScope),
      *sm->CurrentScope);

  const auto z_type = from_target
    ? meta->AssignmentTargetType->LastTypePart()->GnArgGroup->At("T")->TypeVal
    : z_elem->InferType(sm, meta);

  common_errors::RequireNotBorrowed(
    *z_type, *z_elem, "array element type", *sm);
  common_errors::RequireNotVoid(*z_type, *z_elem, "array element", *sm->CurrentScope);

  // Check all elements have the same type as the "correct type". Skip the 0th
  // element if the element type was inferred from the 0th element.
  const auto z_ref = TypeRef::Of(*z_type, *sm->CurrentScope);
  for (
    auto const &c_elem :
    Elems | genex::views::ptr | genex::views::drop(from_target ? 0uz : 1uz)) {
    auto c_type = c_elem->InferType(sm, meta);
    const auto c_ref = TypeRef::Of(*c_type, *sm->CurrentScope);

    RaiseIf<SppTypeMismatchError>(
      not type_compare::Assignable(
        z_ref, c_ref, *sm->CurrentScope, *sm->CurrentScope),
      ERR_ARGS(*z_elem, *z_type, *c_elem, *c_type));

    // A function named as an element stands for the overload the element type
    // asks for.
    fn_values::InstantiateFnValue(c_ref, z_ref, sm, meta);
  }

  // Analyse the inferred array type to generate the generic implementation for
  // future analysis; the first occurrence of "Arr[S32, 3_uz]" will not exist in
  // the symbol table, so add it now.
  _InferredType = _BuildType(sm, meta);
}

/// [CHECKED]
auto spp::asts::ArrayLiteralExplicitElementsAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;

  // Check the memory of each element in the array literal.
  for (auto const &elem : Elems) {
    elem->Stage8_CheckMemory(sm, meta);
    mem_utils::ValidateSymbolMemory(
      *elem, *elem, *sm, meta, {.MarkMoves = false});
  }
}

auto spp::asts::ArrayLiteralExplicitElementsAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  IMPORT_UTILS_AND_UID;

  // Each element is generated, then coerced into the array's element type,
  // as any slot is (variant and function-value). The array lowers to the
  // llvm "[T x n]" type.
  const auto uid = "." + Uid();
  const auto elem_ref = InferTypeRef(sm, meta).Symbol->TypeArgRef("T");
  const auto llvm_elem_ty = codegen::GetLlvmTypeOf(elem_ref, ctx);
  const auto llvm_arr_ty = llvm::ArrayType::get(llvm_elem_ty, Elems.size());
  auto llvm_elems = Vec<Pair<unsigned, llvm::Value*>>{};
  llvm_elems.reserve(Elems.size());
  for (auto i = 0uz; i < Elems.size(); ++i) {
    const auto llvm_elem = codegen::CoerceToSlot(
      Elems[i]->Stage11_CodeGen(sm, meta, ctx), elem_ref,
      Elems[i]->InferTypeRef(sm, meta), *sm, "array.explicit.elem" + uid, ctx);
    SPP_ASSERT(llvm_elem != nullptr);
    llvm_elems.emplace_back(static_cast<unsigned>(i), llvm_elem);
  }

  // A constant array where it can be one, else built in a stack slot
  // ("BuildAggregateInMemory").
  return codegen::BuildAggregateInMemory(
    llvm_arr_ty, std::move(llvm_elems), "array.explicit" + uid, ctx);
}

auto spp::asts::ArrayLiteralExplicitElementsAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // The array of its elements' values. It keeps the type stage 7 settled on.
  auto result = MakeUnique<ArrayLiteralExplicitElementsAst>(
    nullptr, _CompTimeElems(Elems, sm, meta), nullptr);
  result->_InferredType = _InferredType;
  meta->CompTimeResult = std::move(result);
}

auto spp::asts::ArrayLiteralExplicitElementsAst::InferType(
  ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> {
  // The type stage 7 settled on; an array not analysed yet has its type built
  // as it is.
  return _InferredType != nullptr ? _InferredType : _BuildType(sm, meta);
}

auto spp::asts::ArrayLiteralExplicitElementsAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *meta) -> TypeRef {
  // The array type is built as syntax ("Arr[T, n]", "_BuildType"); resolved
  // where it is read.
  return TypeRef::Of(*InferType(sm, meta), *sm->CurrentScope);
}

auto spp::asts::ArrayLiteralExplicitElementsAst::_BuildType(
  ScopeManager *sm, CompilerMetaData *meta) const -> Shared<TypeAst> {
  IMPORT_UTILS;

  // Create a "T" type and "n" size, for the array type. If a pre-defined array
  // type has been given (ie the assignment target type), pull the element type
  // from it so a variant element type is preserved; otherwise use the 0th
  // element's inferred type.
  auto size_tok = MakeUnique<TokenAst>(
    PosStart(), lex::SppTokenType::LX_NUMBER,
    std::to_string(Elems.size()));
  auto size_gen = MakeUnique<IntegerLiteralAst>(
    nullptr, std::move(size_tok), "uz", nullptr);

  auto elem_gen = meta->AssignmentTargetType != nullptr
    and type_predicates::IsTypeArray(
      TypeRef::ForKindCheck(*meta->AssignmentTargetType, *sm->CurrentScope),
      *sm->CurrentScope)
    ? AstCloneShared(
      meta->AssignmentTargetType->LastTypePart()->GnArgGroup->At("T")->TypeVal)
    : Elems[0]->InferType(sm, meta);

  // Create an array type with the inferred element type and size.
  auto array_type = generate::common_types::ArrayType(
    PosStart(), std::move(elem_gen), std::move(size_gen));
  array_type->Stage7_AnalyseSemantics(sm, meta);
  return array_type;
}

auto spp::asts::ArrayLiteralExplicitElementsAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  // Each element is an expression, so map them all.
  auto elems = Vec<Unique<ExpressionAst>>();
  elems.reserve(Elems.size());
  for (auto const &elem : Elems) {
    elems.emplace_back(AstClone(elem->ReadExpr(sub)));
  }
  return MakeShared<ArrayLiteralExplicitElementsAst>(
    AstClone(TokL), std::move(elems), AstClone(TokR));
}

auto spp::asts::ArrayLiteralExplicitElementsAst::IsAllowedInDefault() const ->
  bool {
  // Check every element - one bad one prevents the entire
  // ast from being allowed in this specific context.
  return genex::all_of(
    Elems, [](auto const &x) { return x->IsAllowedInDefault(); });
}

SPP_MOD_END
