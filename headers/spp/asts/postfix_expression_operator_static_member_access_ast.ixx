module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.analyse.utils.member_lookup;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorStaticMemberAccessAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

use_alias(spp::analyse::utils::member_lookup, ResolvedMember);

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

  /// Mark this access as a call's callee ("Vec::from(..)"), so a
  /// generic class named without arguments can be left for the call
  /// to infer ("PostfixExpressionAst::IsReceiverLeftToCall"), as only the call has the arguments.
  /// A fold's ("A::f(xs)..") is never left: each element is a call.
  auto MarkCalleeOfCall(const bool callee = true, const bool fold = false) -> void {
    _IsCalleeOfCall = callee;
    _IsCalleeOfFold = callee and fold;
  }
  SPP_ATTR_NODISCARD auto IsCalleeOfCall() const -> bool { return _IsCalleeOfCall; }
  SPP_ATTR_NODISCARD auto IsCalleeOfFold() const -> bool { return _IsCalleeOfFold; }

  /// Mark the type left-hand-side as written "Self" ("Self::f"), which its
  /// analysis replaces with the type it names: each class reads it as its
  /// own, so an abstract method named through it is the override.
  auto MarkWrittenOnSelf() -> void { _IsWrittenOnSelf = true; }
  SPP_ATTR_NODISCARD auto IsWrittenOnSelf() const -> bool { return _IsWrittenOnSelf; }

private:
  bool _IsCalleeOfCall = false;
  bool _IsCalleeOfFold = false;
  bool _IsWrittenOnSelf = false;

  /// What the access names ("_Resolve"). A copy keeps a namespace's
  /// member, as the left-hand side may be relative to where it was
  /// written (a parameter default, copied to a call site); a type's
  /// is looked up again, where the copy is.
  Opt<ResolvedMember> _Resolved;

  /// Look the name up once, from "sm": a type's member as "::"
  /// reaches it, or failing that, the forwarded-to type's; a
  /// namespace's own. Stage 7 resolves a type's again in its own
  /// scope; every later read reuses it.
  auto _Resolve(ScopeManager const &sm) -> ResolvedMember const&;

  /// Stage 7 with a type on the left ("T::x"): a method or a
  /// constant of it, or of the type it forwards to, visible here.
  auto _AnalyseTypeMember(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Stage 7 with a namespace on the left ("ns::x"): a constant or a
  /// namespace it declares itself, visible here.
  auto _AnalyseNsMember(ScopeManager &sm, CompilerMetaData &meta) -> void;
};
