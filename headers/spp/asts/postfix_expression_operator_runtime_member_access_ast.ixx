module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.analyse.utils.member_lookup;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorRuntimeMemberAccessAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct PostfixExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

use_alias(spp::analyse::utils::member_lookup, ResolvedMember);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorRuntimeMemberAccessAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorRuntimeMemberAccessAst);

  /// The "." token that indicates a runtime member access.
  Unique<TokenAst> TokDot;

  /// The identifier of the member being accessed, ie the name
  /// of the member in the class.
  Shared<IdentifierAst> Name;

  struct {
    Ast *OriginalExpr; // Original asts mapped into member accesses - (try? op for example)
    bool Lowered; // Built by a lowering (".res()", ".await") to call a method the user cannot: no visibility check
  } Source;

  explicit PostfixExpressionOperatorRuntimeMemberAccessAst(
    decltype(TokDot) &&tok_dot,
    decltype(Name) name);

  ~PostfixExpressionOperatorRuntimeMemberAccessAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  /// The address of the field this names: what an assignment to it writes, and what a borrow of it is
  /// ("codegen::LlvmPlaceAddr"). Null for a field carrying no value, which has no storage.
  auto FieldPtr(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value*;

  auto QueryCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto ExprParts() const -> Vec<IdentifierAst*> override;

  /// The call that forwards the left-hand-side to the type this
  /// member was found on, ie the "x.fwd_ref()" of the mapped
  /// access, or "nullptr" when the member belongs to the
  /// left-hand-side's own type. A method call reached through
  /// forwarding needs it, because the forwarded-to value, not
  /// the forwarding object, is the "self" the method is
  /// invoked on.
  SPP_ATTR_NODISCARD auto GetFwdReceiver(CompilerMetaData const &meta) const -> PostfixExpressionAst*;

  /// The position a tuple's or an array's element is named by ("t.0"); none for a field's name. One past every
  /// "std::size_t" is the largest, out of bounds of anything.
  SPP_ATTR_NODISCARD auto ElementIndex() const -> Opt<std::size_t>;

private:
  /// What analysis found a named access to name ("BodyFacts::Members");
  /// asked before then, it is looked up from "sm".
  SPP_ATTR_NODISCARD auto _Resolve(
    ScopeManager &sm, CompilerMetaData &meta) -> ResolvedMember;

  /// Analysis of an element read ("t.0"): the lhs is a tuple or an
  /// array, and the index within its bounds.
  auto _CheckIndexAccess(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The index is within the bound of "type", if that is known
  /// ("type_members::IndexBoundOf").
  auto _CheckIndexBound(TypeRef const &type, ScopeManager &sm, CompilerMetaData &meta) const -> void;

  /// Analysis of a named member ("x.name"): found on the lhs's type,
  /// or reached by forwarding (lowered to "x.fwd_ref().name"), visible, and
  /// reached with "." (an attribute or a method, not a constant).
  auto _CheckNamedAccess(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Code generation: the address of the object the member is in (its lhs,
  /// whose type is "lhs_ref"), loaded out of a borrow, read off
  /// another access, or put in a temporary.
  auto _EmitBasePtr(
    analyse::scopes::TypeRef const &lhs_ref, ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value*;

  /// Code generation: the member's address within the object at "base_ptr":
  /// a named field through the layout's field order, an element of a
  /// tuple or an array by its index.
  auto _EmitFieldPtr(
    analyse::scopes::TypeRef const &lhs_ref, llvm::Value *base_ptr, ScopeManager &sm, codegen::LlvmCtx &ctx) -> llvm::Value*;
};
