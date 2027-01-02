module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.ast_kind;
import spp.asts.convention_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorFunctionCallAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FunctionCallArgumentAst);
use(spp::asts, struct FunctionCallArgumentGroupAst);
use(spp::asts, struct FoldExpressionAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct PostfixExpressionAst);
use(spp::asts, struct PostfixExpressionOperatorStaticMemberAccessAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::utils::body_facts, struct WholePack);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorFunctionCallAst final : PostfixExpressionOperatorAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorFunctionCallAst);

  /// The generic arguments for the function call.
  Unique<GenericArgumentGroupAst> GnArgGroup;

  /// The function arguments for the function call, as written:
  /// analysis works on a copy ("Passed").
  Unique<FunctionCallArgumentGroupAst> FnArgGroup;

  /// The optional ".." fold token. This folds all tuples in the
  /// argument group, calling the function multiple times with
  /// each tuple element as the argument for the non-tuple
  /// parameters it has mapped to.
  Unique<FoldExpressionAst> Fold;

  struct {
    Ast *OriginalExpr;
  } Source;

  explicit PostfixExpressionOperatorFunctionCallAst(
    decltype(GnArgGroup) &&generic_arg_group,
    decltype(FnArgGroup) &&arg_group,
    decltype(Fold) &&fold);

  ~PostfixExpressionOperatorFunctionCallAst() override;

  SPP_ATTR_NODISCARD auto WalksOperand(CompilerMetaData const &meta) const -> bool override;

  SPP_ATTR_NODISCARD auto OnceFrame(CompilerMetaData const &meta) const -> IdentifierAst const* override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto QueryCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// The arguments the call passes ("ResolvedCall::Passed"); as written until
  /// this is analysed.
  SPP_ATTR_NODISCARD auto Passed(CompilerMetaData const &meta) const -> FunctionCallArgumentGroupAst&;

  /// "Passed"'s arguments in the order they are evaluated: as written, where
  /// the group itself is in parameter order ("ResolvedCall::RunOrder").
  SPP_ATTR_NODISCARD auto ArgsAsRun(CompilerMetaData const &meta) const -> Vec<FunctionCallArgumentAst*>;

  /// Whether this is a method called on a value ("obj.m(a)"): its
  /// receiver is the "self" argument, first, and the left-hand side
  /// ("obj.m") names the method rather than being a use of "obj".
  SPP_ATTR_NODISCARD auto HasReceiver(CompilerMetaData const &meta) const -> bool;

  /// Whether "arg" is that receiver: this call's first argument.
  SPP_ATTR_NODISCARD auto IsReceiverArg(FunctionCallArgumentAst const &arg, CompilerMetaData const &meta) const -> bool;

  /// A value called through its function type ("c(x)", "(|| 1)()"): the
  /// callee, held by the call beside its arguments, and how it is held (a
  /// "FunRef" borrowed, a "FunMut" borrowed mutably, a "FunMov" taken).
  SPP_ATTR_NODISCARD auto IndirectCallee(CompilerMetaData const &meta) const
    -> Opt<Pair<ExpressionAst*, ConventionTag>>;

  /// The prototype the call resolved to.
  SPP_ATTR_NODISCARD auto ResolvedProto(CompilerMetaData const &meta) const -> FunctionPrototypeAst*;

  /// Whether the call is made "async" ("BodyFacts::Spawned").
  SPP_ATTR_NODISCARD auto IsAsync(CompilerMetaData const &meta) const -> bool;

private:
  /// Evaluate each of a fold's arguments that is no place into a temporary ("expr_utils::HoistOnce"), which it then
  /// names, as each call reads it. Gives the temporaries, in order. They last as long as an ordinary call's.
  auto _HoistFoldArgs(ScopeManager &sm, CompilerMetaData &meta) -> Vec<Shared<LetStatementInitializedAst>>;

  /// Analysis of a fold ("f(xs).."): lowered to the tuple of one call per
  /// element, over one callee, a method's receiver evaluated once, before
  /// "temps" ("_HoistFoldArgs"). "args" is what each call copies, not analysed.
  auto _AnalyseFold(
    FunctionCallArgumentGroupAst const &args, Vec<Shared<LetStatementInitializedAst>> &&temps, ScopeManager &sm,
    CompilerMetaData &meta) -> void;

  /// A fold's calls of "callee". Over anything open (a template's pack, or an open tuple), whose length is not known,
  /// it is the one call on the first elements, "open" is set, and what is named whole is added to "whole".
  auto _FoldCalls(
    FunctionCallArgumentGroupAst const &args, ExpressionAst const &callee, ScopeManager &sm, CompilerMetaData &meta,
    Vec<WholePack> &whole, bool &open) -> Vec<Unique<ExpressionAst>>;

  /// Analysis of an indirect callee (a closure or function value), called through its function type "indirect":
  /// how the call holds it ("ResolvedCall::Indirect"), and that a "FunMov" is not taken out of a borrow.
  auto _ResolveIndirect(TypeAst const &indirect, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// A functor called through a generic's constraint gives what the
  /// constraint promises, as a closure does ("ResolvedCall::Returned").
  auto _WidenToPromised(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// After a comp-time call: each "&mut" argument's place (by its
  /// parameter's name) takes the value the callee left the parameter
  /// with, as an assignment to it would.
  static auto _WriteBackMutArgs(
    Vec<Pair<Shared<IdentifierAst>, ExpressionAst*>> const &mut_places, ScopeManager &sm,
    CompilerMetaData &meta) -> void;

  /// Generate every argument, in order, for what it does, and give back the
  /// ones that are values, each with its value: a "Void" one is no argument
  /// ("FunctionCallArgumentGroupAst::IsVoidArg"), so the call is not given it.
  auto _ArgValues(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) const
    -> Vec<Pair<FunctionCallArgumentAst*, llvm::Value*>>;

  /// The argument values ("_ArgValues") as the parameters of "proto" take
  /// them: widened into a variant parameter, read out of a borrow given to a
  /// by-value one, and a "!" one as poison of the parameter's type (read off
  /// "fn_ty" where there is one, a generic "sup" method's not resolving here).
  /// For a named function and a value called through its function type alike.
  auto _AdaptedArgs(
    FunctionPrototypeAst const &proto, llvm::FunctionType const *fn_ty, ScopeManager &sm, CompilerMetaData &meta,
    codegen::LlvmCtx &ctx) const
    -> Vec<llvm::Value*>;

  /// The callee's static access, when it left its receiver for this
  /// call to infer ("Vec" in "Vec::from(&[1, 2])"); null otherwise.
  SPP_ATTR_NODISCARD auto _DeferredStaticAccess() const -> PostfixExpressionOperatorStaticMemberAccessAst*;

  /// Write the deferred receiver as the analysed arguments infer it
  /// ("overload_resolution::InferTemplateReceiver"), and analyse the
  /// callee again; as written when nothing is inferred.
  auto _InferStaticReceiver(
    PostfixExpressionOperatorStaticMemberAccessAst &access, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// A temporary lent to a coroutine ("&mk()"), whose frame keeps the borrow, is
  /// named: "let mut $kept.N = mk()", run as its argument is. So it has loans, as any variable, and lasts as long as
  /// they do ("drop_utils::TemporaryRegion::End").
  auto _KeepTemporaries(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// A "GenOnce" called is a frame its caller holds: "let mut $once.N = <the
  /// call, unresumed>" ("ResolvedCall::MakesFrame"), its value "$once.N.res()"
  /// ("BodyFacts::Lowered"). The frame is a temporary, so it ends with the
  /// statement, unless what it yielded is still borrowed
  /// ("drop_utils::TemporaryRegion::End"), and its drop runs the rest of the
  /// body.
  auto _MakeOnceFrame(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// This call again with other arguments ("group"): a fold's call
  /// per element, a spread's call per length. Fresh, so nothing this
  /// call worked out (a fold, a resolved overload) is carried.
  SPP_ATTR_NODISCARD auto _CallWith(
    Unique<FunctionCallArgumentGroupAst> group, CompilerMetaData const &meta) const
    -> Unique<PostfixExpressionOperatorFunctionCallAst>;

  /// Resolve a call spreading an open tuple, as "ResolvedCall::PerLength"
  /// describes. "max_params" is the most parameters (not "self", not
  /// variadic) any candidate has, which bounds the lengths tried.
  auto _ResolveOpenSpread(
    std::size_t spread_index,
    std::size_t max_params,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> void;

  /// Refuse the chosen overload if it returns an abstract type by value
  /// (E45), or takes, returns or measures a "dyn" type by value (E133).
  auto _RequireValueTypes(ScopeManager const &sm, CompilerMetaData const &meta) const -> void;

  /// The "dyn" type ("Dyn[W]", no convention) a method is called on
  /// ("w.m()" with "w: &dyn W"), dispatched on the value's real type
  /// at run time. No type for any other call.
  auto _DynReceiver(ScopeManager &sm, CompilerMetaData &meta) const -> TypeRef;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::PostfixExpressionOperatorFunctionCallAst)
