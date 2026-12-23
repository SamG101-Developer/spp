module;
#include <spp/macros.hpp>

export module spp.asts.binary_expression_ast;
import spp.asts.ast_kind;
import spp.asts.expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(BinaryExpressionAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct LogicalExpressionAst);
use(spp::asts, struct PostfixExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

/// A binary expression between 2 operators, either a normal
/// "+", "*" etc, or a compound assignment operator like "+=".
/// These all map to their method like ".add". Also handles
/// comparison chain collapsing, like Python, and binary
/// folding. Note "is" has its own expression ast, and so do
/// "and" and "or" ("LogicalExpressionAst").
SPP_EXP_CLS struct spp::asts::BinaryExpressionAst final : ExpressionAst {
  SPP_AST_KEY_FUNCTIONS(BinaryExpressionAst);

  /// The left-hand-side value.
  Unique<ExpressionAst> Lhs;

  /// The binary operation token.
  Unique<TokenAst> TokOp;

  /// The right-hand-side value.
  Unique<ExpressionAst> Rhs;

  struct {
    std::size_t OriginalPosStart;
    std::size_t OriginalPosEnd;
  } Source;

  /// The "and" a chain of comparisons ("a < b < c") was lowered to by Stage 7.
  /// Null for anything else.
  SPP_ATTR_NODISCARD auto LoweredChain() const -> LogicalExpressionAst*;

  /// The two operands to the binary expression, left hand side and right hand
  /// side, held until their owning pointers are moved into the function call.
  SPP_ATTR_NODISCARD auto Operands() const
    -> Pair<ExpressionAst const*, ExpressionAst const*>;

  BinaryExpressionAst(
    decltype(Lhs) &&lhs,
    decltype(TokOp) &&tok_op,
    decltype(Rhs) &&rhs);

  ~BinaryExpressionAst() override;

  /// Handle the conversion of a binary expression into a method, collapse
  /// comparison chains, and handle binary folding like "a + .." for tuples.
  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Run the memory check through what this was lowered to.
  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Forward the codegen into what this was lowered to.
  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  /// Resolve the binary operator at compile time, through what this was lowered
  /// to (a mapped function must be "cmp").
  auto EvaluateCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Infer the type from what this was lowered to.
  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  /// The type-ref equivalent.
  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// Do the substitution of the left and right side operators.
  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

  /// Check the left and right side are safe to use in runtime default contexts.
  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;

private:
  /// The compiler-generated function call representing the operation. Shared
  /// with clones. Null for a chain.
  Shared<PostfixExpressionAst> _MappedFn;

  /// See "LoweredChain". A clone has its own, as it may be analysed again.
  Unique<LogicalExpressionAst> _MappedChain;

  /// Temporaries run before the expression, in order, holding an operand that
  /// is read more than once or has to run first, like a chain's first pair
  /// ("f() < g() < h" must bind "f()" and "g()"), a fold's tuple operand
  /// (".. + f()" reads each element off one "f()"), and a compound assignment's
  /// value ("x += f()" runs "f()" before taking "&mut x").
  Vec<Unique<LetStatementInitializedAst>> _ChainTemps;

  /// A template's open pack, or value of an open tuple, this fold is over
  /// (".. + xs"): checked on three elements, the type holding for any length
  /// ("_FoldElements"), and used whole by the memory checks, not element by
  /// element.
  Unique<IdentifierAst> _OpenPack;

  /// Whether folding "_OpenPack" moves its elements: each is neither copied nor
  /// a borrow.
  bool _OpenPackMoves = false;

  /// An open pack's fold of three elements is only the type of every fold of
  /// three or more if the fold of two has it too: each element more is then the
  /// same step again.
  auto _CheckOpenPackFold(
    bool from_left, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// What this was lowered to: the chain or the call.
  SPP_ATTR_NODISCARD auto _Lowered() const -> ExpressionAst&;
};
