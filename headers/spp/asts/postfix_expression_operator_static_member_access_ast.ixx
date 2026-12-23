module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorStaticMemberAccessAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorStaticMemberAccessAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorStaticMemberAccessAst);

  /// The "::" token that indicates a static member access.
  Unique<TokenAst> TokDblColon;

  /// The identifier of the member being accessed, ie the name
  /// of the member in the class.
  Shared<IdentifierAst> Name;

  explicit PostfixExpressionOperatorStaticMemberAccessAst(
    decltype(TokDblColon) &&tok_dbl_colon,
    decltype(Name) &&name);

  ~PostfixExpressionOperatorStaticMemberAccessAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto ExprParts() const -> Vec<IdentifierAst*> override;

  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;

  /// Mark this access as a call's callee ("Vec::from(..)"), so a
  /// generic class named without arguments can be left for the call
  /// to infer ("LeaveReceiverToCall"), as only the call has the arguments.
  /// A fold's ("A::f(xs)..") is never left: each element is a call.
  auto MarkCalleeOfCall(const bool callee = true, const bool fold = false) -> void {
    _IsCalleeOfCall = callee;
    _IsCalleeOfFold = callee and fold;
  }
  SPP_ATTR_NODISCARD auto IsCalleeOfCall() const -> bool { return _IsCalleeOfCall; }
  SPP_ATTR_NODISCARD auto IsCalleeOfFold() const -> bool { return _IsCalleeOfFold; }

  /// Leave the receiver type, a generic class named without its
  /// arguments, for the call ("overload_resolution::InferTemplateReceiver");
  /// the call analyses this access again once it is written.
  auto LeaveReceiverToCall(const bool left) -> void { _IsReceiverLeftToCall = left; }
  SPP_ATTR_NODISCARD auto IsReceiverLeftToCall() const -> bool { return _IsReceiverLeftToCall; }

  /// Mark the type left-hand-side as written "Self" ("Self::f"), which its
  /// analysis replaces with the type it names: each class reads it as its
  /// own, so an abstract method named through it is the override.
  auto MarkWrittenOnSelf() -> void { _IsWrittenOnSelf = true; }
  SPP_ATTR_NODISCARD auto IsWrittenOnSelf() const -> bool { return _IsWrittenOnSelf; }

private:
  bool _IsCalleeOfCall = false;
  bool _IsCalleeOfFold = false;
  bool _IsReceiverLeftToCall = false;
  bool _IsWrittenOnSelf = false;

  /// The type a type left-hand-side names, or the type it forwards
  /// to when the member is reached that way ("_Resolve").
  TypeSymbol *_LhsTypeSymbol;

  /// The namespace a namespace left-hand-side resolved to, kept so a
  /// copy of this access analysed elsewhere (a parameter default at
  /// a call site) still reaches it, as the lhs may be relative.
  Scope const *_LhsNsScope;

  /// The member the access names ("_Resolve"): nullptr for a
  /// namespace inside a namespace, or a name not found.
  VariableSymbol *_Member = nullptr;

  /// The scope "_Member" is read in (the type's, the type it is
  /// forwarded to, or the namespace's); nullptr until resolved.
  Scope const *_MemberScope = nullptr;

  auto LhsNsScope(ScopeManager const &sm) -> Scope const*;

  /// Look the name up once, from "sm": a type's member as "::"
  /// reaches it ("member_lookup::MemberOf"), or failing that, the
  /// forwarded-to type's; a namespace's own. Stage 7 resolves it
  /// again in its own scope; every later read reuses it.
  auto _Resolve(ScopeManager const &sm) -> VariableSymbol*;

  /// Stage 7 with a type on the left ("T::x"): a method or a
  /// constant of it, or of the type it forwards to, visible here.
  auto _AnalyseTypeMember(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Stage 7 with a namespace on the left ("ns::x"): a constant or a
  /// namespace it declares itself, visible here.
  auto _AnalyseNsMember(ScopeManager &sm, CompilerMetaData &meta) -> void;
};
