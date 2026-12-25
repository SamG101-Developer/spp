module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_function_call_ast;
import spp.analyse.scopes.type_key;
import spp.asts.ast_kind;
import spp.asts.convention_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorFunctionCallAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::analyse::scopes, class Scope);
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

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Unique<PostfixExpressionOperatorAst> override;

  auto MarkAsAsync(Ast &async_token) -> void;

  /// The arguments the call passes, analysed: spreads expanded, the
  /// receiver first, and then one keyword argument per parameter of
  /// the overload chosen ("ElaborateCall"). As written until this is
  /// analysed.
  SPP_ATTR_NODISCARD auto Passed() const -> FunctionCallArgumentGroupAst&;

  /// Whether this is a method called on a value ("obj.m(a)"): its
  /// receiver is the "self" argument, first, and the left-hand side
  /// ("obj.m") names the method rather than being a use of "obj".
  SPP_ATTR_NODISCARD auto HasReceiver(CompilerMetaData const &meta) const -> bool;

  /// Whether "arg" is that receiver: this call's first argument.
  SPP_ATTR_NODISCARD auto IsReceiverArg(FunctionCallArgumentAst const &arg, CompilerMetaData const &meta) const -> bool;

  /// A call the compiler inserted to forward a receiver through its "FwdRef"/"FwdMut" sup
  /// ("marker_sups::BuildFwdCall"): a projection of the receiver, not a use of it. The method
  /// called on what it yields judges the borrow ("borrows::RefuseReplacingCallLoans").
  bool IsForwarding = false;

  /// A value called through its function type ("c(x)", "(|| 1)()"): the
  /// callee, held by the call beside its arguments, and how it is held (a
  /// "FunRef" borrowed, a "FunMut" borrowed mutably, a "FunMov" taken).
  SPP_ATTR_NODISCARD auto IndirectCallee(CompilerMetaData const &meta) const
    -> Opt<Pair<ExpressionAst*, ConventionTag>>;

  /// The prototype the call resolved to.
  SPP_ATTR_NODISCARD auto ResolvedProto(CompilerMetaData const &meta) const -> FunctionPrototypeAst*;

  /// Whether the call is made "async".
  SPP_ATTR_NODISCARD auto IsAsync() const -> bool;

  /// Whether the value the call makes holds the borrows it is given: a future, or a generator not resumed where it is
  /// made (an index's "GenOnce" is, and gives its yield).
  SPP_ATTR_NODISCARD auto MakesHolder(CompilerMetaData const &meta) const -> bool;

private:
  /// Evaluate each of a fold's arguments that is no place into a temporary ("_FoldTemps"), which it then names. Gives
  /// the names, by argument: null for one left as it is.
  auto _HoistFoldArgs(ScopeManager &sm, CompilerMetaData &meta) -> Vec<Shared<IdentifierAst>>;

  /// Stage 7 of a fold ("f(xs).."): one call per element over one callee, a method's receiver evaluated once. "args"
  /// is what each call copies, not analysed, and "temps" the temporaries in it ("_HoistFoldArgs").
  auto _AnalyseFold(
    FunctionCallArgumentGroupAst const &args, Vec<Shared<IdentifierAst>> const &temps, ScopeManager &sm,
    CompilerMetaData &meta) -> void;

  /// Stage 7 for an indirect callee (a closure or function value), called through its function type "indirect":
  /// how the call holds it ("_IndirectInfo"), and that a "FunMov" is not taken out of a borrow.
  auto _ResolveIndirect(TypeAst const &indirect, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// After a comp-time call: each "&mut" argument's place (by its
  /// parameter's name) takes the value the callee left the parameter
  /// with, as an assignment to it would.
  static auto _WriteBackMutArgs(
    Vec<Pair<Shared<IdentifierAst>, ExpressionAst*>> const &mut_places, ScopeManager &sm,
    CompilerMetaData &meta) -> void;

  /// "Passed", null until stage 7.
  Unique<FunctionCallArgumentGroupAst> _Passed;

  /// How the call holds a value called through its function type (a
  /// closure, a "FunXxx" held in a variable): a "FunRef" borrowed, a
  /// "FunMut" borrowed mutably, a "FunMov" taken. "Callee" is the
  /// value's own type, without its borrow, which lays out its
  /// "{ fn_ptr, env_ptr }"; "FnSup" the function type it superimposes,
  /// whose "Out" is what the value returns.
  struct _IndirectInfo {
    ConventionTag Conv;
    Shared<TypeRef> Callee;
    Shared<TypeRef> FnSup;
    bool Borrowed;
  };

  /// What stage 7 decided about the call. A fold, and a call spreading
  /// an open tuple, choose no overload themselves (their calls do), so
  /// they have no "Proto".
  struct _ResolvedCall {
    /// The overload chosen, and the scope it is in.
    Scope const *FnScope = nullptr;
    FunctionPrototypeAst *Proto = nullptr;

    /// What "Self" stands for at this call, decided with the overload
    /// ("PassedOverload::SelfId").
    analyse::scopes::TypeId SelfId = nullptr;

    /// "PassedOverload::HasReceiver".
    bool HasReceiver = false;

    /// Set for a value called through its function type.
    Opt<_IndirectInfo> Indirect = Nullopt;

    /// For a call through a "dyn" type, the vtable slot of the method
    /// called ("dyn_dispatch::SlotIndexOf"); none for any other call.
    Opt<std::size_t> DynSlot = Nullopt;

    /// Whether a "GenOnce" called is resumed where it is called, and
    /// if so whether what it yields is a borrow, which may point into
    /// its frame ("CompilerMetaData::FrameHome").
    bool AutoResumes = false;
    bool YieldsBorrow = false;

    /// The call's type, where no overload's return type gives it:
    /// - a fold whose callee returns "Void" is "Void", not a tuple of
    ///   them, and can stand as a statement ("drop(xs)..");
    /// - a fold over an open pack is the open tuple of a hidden result
    ///   pack ("packs::DeclareHiddenPack"), as long as the pack;
    /// - a call spreading an open tuple has the type its calls agree
    ///   on ("_OpenSpreadAsts").
    Shared<TypeAst> Type = nullptr;
  };

  _ResolvedCall _Resolved;

  /// The return type "InferType" built, analysed, in the scope it
  /// was spelled in ("_InferredIn"), kept so it is built once there.
  Shared<TypeAst> _Inferred;
  Scope const *_InferredIn = nullptr;

  /// A fold's calls, one per element, each a whole call over
  /// "_FoldCallee" ("PostfixExpressionAst::NewOverAnalysedLhs").
  Vec<Unique<PostfixExpressionAst>> _FoldedAsts;

  /// What a fold's calls call: the left-hand side, or for a method
  /// on a receiver that is no place ("make().m(xs)..") the method on
  /// the temporary the receiver was evaluated into, once.
  Shared<ExpressionAst> _FoldCallee;

  /// What a fold evaluates once, in order, before its calls
  /// ("expr_utils::HoistOnce"): a receiver, then each argument that
  /// is no place, folded or not. Each call reads the temporaries.
  Vec<Unique<LetStatementInitializedAst>> _FoldTemps;

  /// The temporaries in "_FoldTemps" its calls do not take (a
  /// receiver or argument only borrowed, or any, when no call reads
  /// it), and what of them is still owned after the calls: dropped
  /// there ("BodyFacts::Ends"), so each lasts as long as
  /// the fold.
  Vec<Shared<IdentifierAst>> _FoldUnconsumed;

  /// The variables of unknown length this fold is over, a template's open packs and open tuples ("j(xs)..", "j(t)..",
  /// "t: Tup[Ts]"): one call is checked, on their first element, and the memory checks take each whole (pack-design.md
  /// phase 7).
  Vec<Unique<IdentifierAst>> _OpenFolded;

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

  Ast *_IsAsync;

  /// A "GenOnce" called is a frame its caller holds: "let mut $once.N = <the
  /// call, unresumed>" ("_IsFrameCall"), its value "$once.N.res()". The frame
  /// is a temporary, so it ends with the statement, unless what it yielded is
  /// still borrowed ("drop_utils::TemporaryRegion::End"), and its drop runs
  /// the rest of the body.
  Unique<LetStatementInitializedAst> _OnceLet;
  Unique<PostfixExpressionAst> _OnceRes;

  /// The call "_OnceLet" makes the frame with: typed as the "GenOnce".
  bool _IsFrameCall = false;

  auto _MakeOnceFrame(ScopeManager &sm, CompilerMetaData &meta) -> void;

  auto _HandleFnFolding(
    FunctionCallArgumentGroupAst const &args,
    Vec<Shared<IdentifierAst>> const &temps,
    ScopeManager &sm,
    CompilerMetaData &meta,
    Vec<Shared<IdentifierAst>> &unconsumed,
    bool &open)
    -> Vec<Unique<PostfixExpressionAst>>;

  /// This call again with other arguments ("group"): a fold's call
  /// per element, a spread's call per length. Fresh, so nothing this
  /// call worked out (a fold, a resolved overload) is carried.
  SPP_ATTR_NODISCARD auto _CallWith(
    Unique<FunctionCallArgumentGroupAst> group) const
    -> Unique<PostfixExpressionOperatorFunctionCallAst>;

  /// A call spreading an open tuple ("f(..b)" in a template, "b" a
  /// variadic parameter) is not resolved itself: one call per pack
  /// length is, each with that many of the pack's elements ("b.0",
  /// ...), and one more with the pack's remainder still open, which
  /// only a variadic parameter takes. Every one must resolve, to one
  /// return type, which is this call's. Each instance, where the pack
  /// is a tuple, resolves the call as written.
  Vec<Unique<PostfixExpressionOperatorFunctionCallAst>> _OpenSpreadAsts;

  /// Set on the last call "_ResolveOpenSpread" builds, whose open
  /// remainder must reach a variadic parameter rather than being
  /// split per length again.
  bool _IsOpenSpreadRemainder = false;

  /// Resolve a call spreading an open tuple, as "_OpenSpreadAsts"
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
