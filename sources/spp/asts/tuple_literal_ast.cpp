module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.tuple_literal_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.packs;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.spread_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_aggregate;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, SpreadExpressionAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// The value an element gives: a spread's tuple, or the element itself.
  static auto ValueOf(ExpressionAst &elem) -> ExpressionAst&;
}

auto spp::asts::ValueOf(ExpressionAst &elem) -> ExpressionAst& {
  const auto spread = elem.To<SpreadExpressionAst>();
  return spread != nullptr ? *spread->Expr : elem;
}

SPP_MOD_BEGIN
spp::asts::TupleLiteralAst::TupleLiteralAst(
  decltype(TokL) &&tok_l,
  decltype(Elems) &&elements,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Elems(std::move(elements)),
  TokR(std::move(tok_r)) {
  // Default the two tokens, where they would have been written.
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokL, SppTokenType::TK_LEFT_PARENTHESIS, "(",
    Elems.empty() ? 0 : Elems.front()->PosStart());
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokR, SppTokenType::TK_RIGHT_PARENTHESIS, ")",
    Elems.empty() ? 0 : Elems.back()->PosEnd());
}

spp::asts::TupleLiteralAst::~TupleLiteralAst() = default;

auto spp::asts::TupleLiteralAst::EqualsTupleLiteral(
  TupleLiteralAst const &other) const -> Ordering {
  // If two tuple asts don't have the same size, they cannot be equal.
  if (Elems.size() != other.Elems.size()) { return Ordering::less; }

  // Ensure each element of the two tuple literals are equal.
  if (genex::all_of(
    genex::views::zip(Elems | genex::views::ptr, other.Elems | genex::views::ptr),
    [](auto const &pair) { return *spp::get<0>(pair) == *spp::get<1>(pair); })) {
    return Ordering::equal;
  }
  return Ordering::less;
}

auto spp::asts::TupleLiteralAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsTupleLiteral(*this);
}

auto spp::asts::TupleLiteralAst::PosStart() const -> std::size_t {
  // Use the "(" token (always set: the constructor defaults it).
  return TokL->PosStart();
}

auto spp::asts::TupleLiteralAst::PosEnd() const -> std::size_t {
  // Use the ")" token (always set: the constructor defaults it).
  return TokR->PosEnd();
}

auto spp::asts::TupleLiteralAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast, and the type stage 7 settled
  // on, as an array literal's clone does.
  auto ast = MakeUnique<TupleLiteralAst>(
    AstClone(TokL),
    AstCloneVec(Elems),
    AstClone(TokR));
  ast->_InferredType = _InferredType;
  ast->_SpreadTemps = AstCloneVec(_SpreadTemps);
  return ast;
}

auto spp::asts::TupleLiteralAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_EXTEND(Elems, ", ");
  if (Elems.size() == 1 and Elems[0]->To<SpreadExpressionAst>() == nullptr) { SPP_STRING_APPEND_RAW(","); }
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::TupleLiteralAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Expand each spread of a closed tuple into its elements ("(a, ..t)" is
  // "(a, t.0, t.1)"). An open one's (a template's pack) stays, giving the type
  // its elements ("_ElementTypes"); each instance expands it.
  auto elems = Vec<Unique<ExpressionAst>>();
  elems.reserve(Elems.size());
  for (auto &elem : Elems) {
    const auto spr = elem->To<SpreadExpressionAst>();
    auto exp = spr != nullptr
      ? expr_utils::ExpandTupleSpread(*spr->Expr, *spr->TokUnpack, sm, meta)
      : Nullopt;

    // An element that is not a closed tuple's spread is kept as written: a
    // plain element, or an open spread (a template's pack). A borrowed pack's
    // elements are borrows, and a tuple holds none: decided off the pack here.
    if (not exp.has_value()) {
      const auto pack_name = spr != nullptr ? spr->Expr->To<IdentifierAst>() : nullptr;
      const auto pack = pack_name != nullptr ? sm.CurrentScope->FindVarSymbol(FromPtr(pack_name)) : nullptr;
      RaiseIf<SppSecondClassBorrowViolationError>(
        pack != nullptr and pack->Pack.has_value()
        and pack->Pack->Element->GetConvention() != nullptr,
        ERR_ARGS(*spr, *pack->Pack->Element, "tuple element type"));

      elems.emplace_back(std::move(elem));
      continue;
    }
    if (exp->Temp != nullptr) { _SpreadTemps.emplace_back(std::move(exp->Temp)); }
    for (auto &part : exp->Elems) { elems.emplace_back(std::move(part)); }
  }
  Elems = std::move(elems);

  // Analyse each element, require it to be a value, and owned by the tuple, not
  // borrowed.
  for (auto const &elem : Elems) {
    elem->Stage7_AnalyseSemantics(sm, meta);
    common_errors::RequirePrimary(ValueOf(*elem), sm);
    const auto elem_type = elem->InferType(sm, meta);
    common_errors::RequireNotBorrowed(
      *elem_type, *elem, "tuple element type", sm);
  }

  // Analyse the inferred tuple type to generate the generic implementation.
  _InferredType = _BuildType(sm, meta);
}

auto spp::asts::TupleLiteralAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Check the memory of each element in the tuple literal, after the
  // temporaries spread elements are read off.
  for (auto const &temp : _SpreadTemps) { temp->Stage8_CheckMemory(sm, meta); }
  for (auto const &elem : Elems) {
    elem->Stage8_CheckMemory(sm, meta);
    mem_utils::ValidateSymbolMemory(*elem, *elem, sm, meta, {.MarkMoves = false});
  }
}

auto spp::asts::TupleLiteralAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;
  for (auto const &temp : _SpreadTemps) { temp->Stage11_CodeGen(sm, meta, ctx); }

  // The tuple lowers to a struct of its element types, kept in declaration
  // order, less any element carrying no value ("(Void, S32)"): it takes no
  // field, so each element's field is read off the layout's index map, as a
  // named attribute's is. A valueless element is still generated, for what it
  // does. Each is coerced into the tuple's element type, as any slot is: a
  // comp-time value's can be a variant's member ("cmp k = (n, 1)", where "n" is
  // an "Opt[S32]").
  const auto tuple_ref = InferTypeRef(sm, meta).WithoutConvention();
  const auto llvm_type = codegen::GetLlvmTypeOf(tuple_ref, ctx);
  SPP_ASSERT(llvm_type != nullptr and tuple_ref.Symbol != nullptr);
  const auto elem_refs = tuple_ref.Symbol->TypeArgRefs();
  SPP_ASSERT(elem_refs.size() == Elems.size());
  auto fields = Vec<Pair<unsigned, llvm::Value*>>();
  fields.reserve(Elems.size());
  for (auto i = 0uz; i < Elems.size(); ++i) {
    const auto elem_value = Elems[i]->Stage11_CodeGen(sm, meta, ctx);
    if (elem_value == nullptr or codegen::IsValuelessType(elem_value->getType())) { continue; }
    fields.emplace_back(
      codegen::GetPhysicalFieldIndex(*tuple_ref.Symbol->LlvmInfo, i), codegen::CoerceToSlot(
        elem_value, elem_refs[i], Elems[i]->InferTypeRef(sm, meta), sm, "tuple.elem", ctx));
  }

  // A constant tuple where it can be one, else built in a stack slot.
  return codegen::BuildAggregateInMemory(
    llvm_type, std::move(fields), "tuple", ctx);
}

auto spp::asts::TupleLiteralAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // The tuple of its elements' values. It keeps the type stage 7 settled on
  // ("(None, 1_u64)" as an "(Opt[U64], U64)"), as an array literal's value
  // does, not its elements' own.
  auto result = MakeUnique<TupleLiteralAst>(
    nullptr, _CompTimeElems(Elems, sm, meta), nullptr);
  result->_InferredType = _InferredType;
  meta.CompTimeResult = std::move(result);
}

auto spp::asts::TupleLiteralAst::SettleType(
  Shared<TypeAst> type) -> void {
  _InferredType = std::move(type);
}

auto spp::asts::TupleLiteralAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  // The type stage 7 settled on; a tuple not analysed yet has its type built as
  // it is.
  return _InferredType != nullptr ? _InferredType : _BuildType(sm, meta);
}

auto spp::asts::TupleLiteralAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // The tuple type is built as syntax ("Tup[...]", "_BuildType"); resolved
  // where it is read.
  return TypeRef::Of(*InferType(sm, meta), *sm.CurrentScope);
}

auto spp::asts::TupleLiteralAst::_BuildType(
  ScopeManager &sm, CompilerMetaData &meta) const -> Shared<TypeAst> {
  // The tuple of the elements' types, analysed.
  auto tuple_type = generate::common_types::TupleType(
    PosStart(), _ElementTypes(Elems, sm, meta));
  tuple_type->Stage7_AnalyseSemantics(sm, meta);
  return tuple_type;
}

auto spp::asts::TupleLiteralAst::_ElementTypes(
  const Span<Unique<ExpressionAst> const> elems, ScopeManager &sm,
  CompilerMetaData &meta) -> Vec<Shared<TypeAst>> {
  // Each element's types in turn, a spread's pack giving several.
  auto types_gen = Vec<Shared<TypeAst>>();
  for (auto const &elem : elems) { AppendElementTypes(types_gen, *elem, sm, meta); }
  return types_gen;
}

auto spp::asts::TupleLiteralAst::AppendElementTypes(
  Vec<Shared<TypeAst>> &out, ExpressionAst &elem, ScopeManager &sm,
  CompilerMetaData &meta, const bool strip_conventions) -> void {
  // Infer the type of the element. If we are stripping the conventions, then
  // remove them before any more processing.
  auto type = elem.InferType(sm, meta);
  if (strip_conventions) { type = AstCloneShared(type->WithoutConvention()); }

  // For a spread expression that is being moved from into this tuple, add the
  // types of each part of that pack into the type list.
  if (elem.To<SpreadExpressionAst>() != nullptr and type->GetConvention() == nullptr) {
    for (const auto arg : type->LastTypePart()->GnArgGroup->GetTypeArgs()) {
      out.emplace_back(arg->TypeVal->WithSourceSpanAt(elem));
    }
    return;
  }

  // Otherwise, get the type's symbol, and qualify it, and set it into the type
  // list.
  const auto sym = sm.CurrentScope->FindTypeSymbol(
    FromPtr(type->WithoutConvention().get()));
  if (sym != nullptr and sym->IsGn() and sym->AsBound() != sym) {
    type = sym->AsBound()->FqName()->WithConvention(AstClone(type->GetConvention()));
  }
  out.emplace_back(type->WithSourceSpanAt(elem));
}

auto spp::asts::TupleLiteralAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  IMPORT_UTILS;
  // Each element is an expression so substitute them all too. An element naming
  // a comp pack ("ns" in the pack "(0_uz, ns)" a variadic argument list is
  // collected into) spreads into the elements of the tuple it is bound to, as a
  // type pack does in "Tup[S32, Ts]".
  auto elems = Vec<Unique<ExpressionAst>>();
  elems.reserve(Elems.size());
  for (auto const &elem : Elems) {
    auto sub_elem = elem->ReadExpr(sub);

    // A spread of a comp pack, read as the tuple literal it is bound to, is its
    // elements.
    if (const auto spread = sub_elem->To<SpreadExpressionAst>(); spread != nullptr) {
      if (const auto tuple = spread->Expr->To<TupleLiteralAst>(); tuple != nullptr) {
        for (auto const &inner : tuple->Elems) { elems.emplace_back(AstClone(inner)); }
        continue;
      }
    }
    const auto id = elem->To<IdentifierAst>();
    const auto pack = id != nullptr ? sub.Written->FindVarSymbol(FromPtr(id)) : nullptr;
    if (pack != nullptr and pack->IsVariadic and sub_elem->To<TupleLiteralAst>() != nullptr) {
      for (auto const *inner : packs::CompPackElements(*sub_elem)) {
        elems.emplace_back(AstClone(inner));
      }
      continue;
    }
    elems.emplace_back(AstClone(sub_elem));
  }
  return MakeShared<TupleLiteralAst>(AstClone(TokL), std::move(elems), AstClone(TokR));
}

SPP_MOD_END
