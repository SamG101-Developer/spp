module;
#include <spp/macros.hpp>

export module spp.analyse.utils.operator_desugaring;
import spp.lex.tokens;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::utils::body_facts, struct WholePack);
use(spp::asts, struct Ast);
use(spp::asts, struct FunctionCallArgumentGroupAst);
use(spp::asts, struct BinaryExpressionAst);
use(spp::asts, struct CaseExpressionAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct IsExpressionAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct LogicalExpressionAst);
use(spp::asts, struct PostfixExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts::meta, struct CompilerMetaData);

namespace spp::analyse::utils::operator_desugaring {
  /// A mapping of the binary operators to the appropriate
  /// method names from the operator overloading classes.
  SPP_EXP_CLS const auto kBinMethods = Map<lex::SppTokenType, Str>{
    {lex::SppTokenType::TK_EQ, "eq"}, {lex::SppTokenType::TK_NE, "ne"},
    {lex::SppTokenType::TK_LT, "lt"}, {lex::SppTokenType::TK_LE, "le"},
    {lex::SppTokenType::TK_GT, "gt"}, {lex::SppTokenType::TK_GE, "ge"},
    {lex::SppTokenType::TK_BIT_IOR, "bit_ior"},
    {lex::SppTokenType::TK_BIT_XOR, "bit_xor"},
    {lex::SppTokenType::TK_BIT_AND, "bit_and"},
    {lex::SppTokenType::TK_BIT_SHL, "bit_shl"},
    {lex::SppTokenType::TK_BIT_SHR, "bit_shr"},
    {lex::SppTokenType::TK_ADD, "add"}, {lex::SppTokenType::TK_SUB, "sub"},
    {lex::SppTokenType::TK_MUL, "mul"}, {lex::SppTokenType::TK_DIV, "div"},
    {lex::SppTokenType::TK_REM, "rem"}, {lex::SppTokenType::TK_POW, "pow"},
    {lex::SppTokenType::TK_BIT_IOR_ASSIGN, "bit_ior_assign"},
    {lex::SppTokenType::TK_BIT_XOR_ASSIGN, "bit_xor_assign"},
    {lex::SppTokenType::TK_BIT_AND_ASSIGN, "bit_and_assign"},
    {lex::SppTokenType::TK_BIT_SHL_ASSIGN, "bit_shl_assign"},
    {lex::SppTokenType::TK_BIT_SHR_ASSIGN, "bit_shr_assign"},
    {lex::SppTokenType::TK_ADD_ASSIGN, "add_assign"},
    {lex::SppTokenType::TK_SUB_ASSIGN, "sub_assign"},
    {lex::SppTokenType::TK_MUL_ASSIGN, "mul_assign"},
    {lex::SppTokenType::TK_DIV_ASSIGN, "div_assign"},
    {lex::SppTokenType::TK_REM_ASSIGN, "rem_assign"},
    {lex::SppTokenType::TK_POW_ASSIGN, "pow_assign"}
  };

  /// A mapping of the unary operators to the appropriate
  /// method names from the operator overloading classes.
  SPP_EXP_CLS const auto kUnMethods = Map<lex::SppTokenType, Str>{
    {lex::SppTokenType::TK_BIT_NOT, "bit_not"}
  };

  /// The list of binary comparison operators, used during
  /// comparison collapsing. Limited to the standard 6
  /// "<, >, <=, >=, ==, !=".
  SPP_EXP_CLS constexpr auto kBinComparisonOps = Arr{
    lex::SppTokenType::TK_EQ,
    lex::SppTokenType::TK_NE,
    lex::SppTokenType::TK_LT,
    lex::SppTokenType::TK_GT,
    lex::SppTokenType::TK_LE,
    lex::SppTokenType::TK_GE
  };

  /// The ast for "lhs op rhs": a "LogicalExpressionAst" for "and" and "or", a
  /// "BinaryExpressionAst" for anything else.
  SPP_EXP_FUN auto MakeOperator(
    Unique<ExpressionAst> &&lhs,
    Unique<TokenAst> &&tok_op,
    Unique<ExpressionAst> &&rhs)
    -> Unique<ExpressionAst>;

  /// An operator between two operands, whichever ast holds it.
  SPP_EXP_CLS struct Operation {
    lex::SppTokenType Op;
    ExpressionAst const &Lhs;
    ExpressionAst const &Rhs;
  };

  /// "expr" as an operator between two operands: an "and", an "or" or a binary
  /// operator, as written, so the last of a chain's. None for any other
  /// expression.
  SPP_EXP_FUN auto OperationOf(
    ExpressionAst const &expr)
    -> Opt<Operation>;

  /// What is known of a fold once it is written out ("ExpandFold").
  SPP_EXP_CLS struct Fold {
    /// Whether the ".." is on the left (".. + t").
    bool FromLeft = false;

    /// A template's open pack, or value of an open tuple, the fold is over:
    /// three elements stand for any length. Null for any other operand.
    Shared<IdentifierAst> OpenPack;
  };

  /// How a fold over "name", an open pack or a value of an open tuple, uses all
  /// of it, whose elements it "borrows" or takes.
  SPP_EXP_FUN auto UseWhole(
    Shared<IdentifierAst> name, bool borrows, ScopeManager const &sm)
    -> WholePack;

  /// Write a fold out in place: its elements read off the tuple or pack and
  /// combined, for "t = (0, 1, 2, 3)" as "(((t.0 + t.1) + t.2) + t.3)" for
  /// ".. + t", and "(t.0 + (t.1 + (t.2 + t.3)))" for "t + ..", the outermost
  /// pair left in "lhs" and "rhs". An operand that is no place is bound to a
  /// temporary first, added to "temps". None if neither side is "..".
  SPP_EXP_FUN auto ExpandFold(
    Unique<ExpressionAst> &lhs,
    TokenAst const &tok_op,
    Unique<ExpressionAst> &rhs,
    Vec<Shared<LetStatementInitializedAst>> &temps,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> Opt<Fold>;

  /// A chain of comparisons ("a < b < c"): its operands, and the operators
  /// between them.
  SPP_EXP_CLS struct ComparisonChain {
    Vec<ExpressionAst const*> Operands;
    Vec<TokenAst const*> Ops;
  };

  /// The chain "lhs op rhs" is, written left-nested ("((a < b) < c) < d"), or
  /// none. A parenthesised comparison ("(a < b) < c") is an operand, not part
  /// of the chain.
  SPP_EXP_FUN auto ComparisonChainOf(
    ExpressionAst const &lhs, TokenAst const &tok_op, ExpressionAst const &rhs)
    -> Opt<ComparisonChain>;

  /// Lower a chain of comparisons ("a < b < c") into an "and" of
  /// its pairs, evaluated left to right and only as far as the
  /// chain is true, each operand once: the first two into "temps"
  /// (run before the chain), each later middle one bound in a
  /// block of the "and" that reaches it. Null for anything that
  /// is not a chain.
  SPP_EXP_FUN auto LowerComparisonChain(
    ExpressionAst const &lhs,
    TokenAst const &tok_op,
    ExpressionAst const &rhs,
    ScopeManager &sm,
    CompilerMetaData &meta,
    Vec<Shared<LetStatementInitializedAst>> &temps)
    -> Unique<LogicalExpressionAst>;

  /// Convert the binary expression to the equivalent
  /// function call, based on the above mapping. For example,
  /// "a + b" becomes "a.add(b)" which on analysis generates
  /// "S32::add(a, b)" or whatever the type is.
  SPP_EXP_FUN auto ConvertBinExprToFnCall(
    BinaryExpressionAst &bin_expr,
    Unique<ExpressionAst> &&lhs,
    Unique<ExpressionAst> &&rhs)
    -> Unique<PostfixExpressionAst>;

  /// Convert the is expression to the equivalent "case"
  /// expression: "a is P" becomes "case a { P { true } else
  /// { false } }", over "subject" (what holds "a"), marked as
  /// lowered from an "is". Its pattern's bindings are what the
  /// "is" binds. The "is" keeps its operands, so a clone of it
  /// can be analysed again.
  SPP_EXP_FUN auto ConvertIsExprToCase(
    IsExpressionAst const &is_expr,
    Unique<ExpressionAst> &&subject,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> Unique<CaseExpressionAst>;

  /// The index and slice operators' shared check: the left-hand side "lhs" is a value whose type has a scope to look
  /// its "index_*" / "slice_*" methods up in. A function value (a "$" mock) is not; "op" is where the error points.
  SPP_EXP_FUN auto CheckIndexable(
    Ast const &op,
    ExpressionAst &lhs,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> void;

  /// An operator on the left-hand side "lhs" mapped to a call of its method: "lhs.method(args)", built at "pos",
  /// remembering "op" as what it was written as, and analysed. A "lowered" access may reach a private method (an
  /// "await"'s "await_", a resume's "send").
  SPP_EXP_FUN auto MapToMethodCall(
    Ast &op,
    ExpressionAst &lhs,
    std::size_t pos,
    StrView method,
    Vec<Unique<ExpressionAst>> &&args,
    ScopeManager &sm,
    CompilerMetaData &meta,
    bool lowered = false)
    -> Shared<PostfixExpressionAst>;

  /// "MapToMethodCall" with the call's arguments as written (keywords, conventions).
  SPP_EXP_FUN auto MapToMethodCall(
    Ast &op,
    ExpressionAst &lhs,
    std::size_t pos,
    StrView method,
    Unique<FunctionCallArgumentGroupAst> &&arg_group,
    ScopeManager &sm,
    CompilerMetaData &meta,
    bool lowered = false)
    -> Shared<PostfixExpressionAst>;
}
