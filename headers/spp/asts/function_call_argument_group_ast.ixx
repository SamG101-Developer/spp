module;
#include <spp/macros.hpp>

export module spp.asts.function_call_argument_group_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import std;

use_common(FunctionCallArgumentGroupAst);
use(spp::asts, struct FunctionCallArgumentAst);
use(spp::asts, struct FunctionCallArgumentKeywordAst);
use(spp::asts, struct FunctionCallArgumentPositionalAst);
use(spp::asts, struct PostfixExpressionOperatorFunctionCallAst);
use(spp::asts, struct TokenAst);
use(spp::analyse::scopes, struct TypeRef);

/// A group of function call arguments, grouping multiple
/// positional or keyword arguments together in a function call.
SPP_EXP_CLS struct spp::asts::FunctionCallArgumentGroupAst final : Ast {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(FunctionCallArgumentGroupAst);

  /// The "(" token that opens the argument group.
  Unique<TokenAst> TokL;

  /// The arguments in the group, which can be both positional
  /// and keyword arguments.
  Vec<Unique<FunctionCallArgumentAst>> Args;

  /// Per argument, the type the callee expects there when every
  /// overload agrees on it (see "ExpectedArgTypes"), set by the
  /// call before this group is analysed. An argument that is an
  /// overloaded call resolves its return type against it, and an array or tuple
  /// literal types its elements by it.
  Vec<Shared<analyse::scopes::TypeRef>> ExpectedTypes;

  /// The ")" token that closes the argument group.
  Unique<TokenAst> TokR;

  static auto NewEmpty() -> Unique<FunctionCallArgumentGroupAst>;

  FunctionCallArgumentGroupAst(
    decltype(TokL) &&tok_l,
    decltype(Args) &&args,
    decltype(TokR) &&tok_r);

  ~FunctionCallArgumentGroupAst() override;

  SPP_ATTR_NODISCARD auto GetAllArgs() const -> Vec<FunctionCallArgumentAst*>;

  SPP_ATTR_NODISCARD auto GetKeywordArgs() const -> Vec<FunctionCallArgumentKeywordAst*>;

  /// Whether "arg"'s value is of type "Void": a value of type "Void" is no
  /// value, so an argument of it is no argument ("IsVoidParam" for the
  /// parameter side). It is still evaluated, for what it does.
  SPP_ATTR_NODISCARD static auto IsVoidArg(
    FunctionCallArgumentAst const &arg, ScopeManager &sm,
    CompilerMetaData &meta) -> bool;

  auto Stage7_AnalyseSemantics(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Stage 8 for the arguments of "call": what it resolved to (a
  /// coroutine pins its borrows), whether it is "async", and which
  /// argument is its receiver decide the memory rules. Without a call
  /// (the override), the arguments are checked as plain values.
  auto CheckMemoryFor(
    Opt<PostfixExpressionOperatorFunctionCallAst&> call, ScopeManager &sm, CompilerMetaData &meta) -> void;

  auto At(const char *key) const -> FunctionCallArgumentAst const*;

};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::FunctionCallArgumentGroupAst)
