module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_ast;
import spp.asts.ast_kind;
import spp.asts.expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.functions;
import spp.utils.interner;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct PostfixExpressionOperatorAst);
use(spp::asts, struct PackElementCloneGuard);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::PostfixExpressionAst final : ExpressionAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionAst);

  /// The base expression the postfix operation is applied to. A type
  /// ("A" in "A::f") stays as written: read "Operand".
  Unique<ExpressionAst> Lhs;

  /// The postfix operator, indicating the type of operation
  /// being performed.
  Unique<PostfixExpressionOperatorAst> Op;

  PostfixExpressionAst(
    decltype(Lhs) &&lhs,
    decltype(Op) &&op);

  ~PostfixExpressionAst() override;

  /// A postfix expression over "lhs" that is analysed already, so
  /// held by reference ("OperandRefAst"): an operator mapped to a
  /// call over its operand ("x.await", "x[i]") builds one.
  static auto NewOverAnalysedLhs(
    decltype(Lhs) &&lhs, decltype(Op) &&op) -> Unique<PostfixExpressionAst>;

  /// What the operator applies to: the type a type "Lhs" names, once
  /// it is resolved, and "Lhs" itself for anything else.
  SPP_ATTR_NODISCARD auto Operand() const -> ExpressionAst&;

  /// Whether "Lhs" is a generic class analysed without the arguments it
  /// needs ("Vec" in "Vec::from(..)"), left for the call to infer.
  SPP_ATTR_NODISCARD auto IsReceiverLeftToCall() const -> bool;

  /// Take the type the call inferred for it, to be analysed again as if
  /// it had been written.
  auto InferReceiverAs(Shared<TypeAst> type) -> void;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto ExprParts() const -> Vec<IdentifierAst*> override;

  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

private:
  /// The type a type "Lhs" resolved to ("Operand").
  Shared<TypeAst> _LhsType;

  /// "Lhs", when it is itself a field read ("x.a" in "x.a.b").
  SPP_ATTR_NODISCARD auto _InnerFieldRead() const -> PostfixExpressionAst*;

  /// Stage 8 for the field read ending a chain ("mk().a.b"): a chain
  /// starting at a temporary drops the rest of it as the statement ends,
  /// less what is moved out ("BodyFacts::ReceiverRests", on the first).
  auto _TakeFieldsOffTemporary(ScopeManager &sm, CompilerMetaData &meta) -> void;
};

/// While it lives, a clone of "xs.N", for "xs" a closed pack it names, is the identifier of that element's parameter
/// ("xs#N", "analyse::utils::packs::PackElementName"): an instantiation's body is cloned from its template's under
/// one, so each element is a name of its own to every check (pack-design.md phase 4). An index past the pack is left
/// as written, an out-of-bounds access (E11). Keyed by the pack's name, to its element count; nests by replacing.
SPP_EXP_CLS struct spp::asts::PackElementCloneGuard {
  explicit PackElementCloneGuard(Map<utils::InternedId, std::size_t> packs);

private:
  spp::utils::functions::ScopedAssign<Map<utils::InternedId, std::size_t>> _Packs;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::PostfixExpressionAst)
