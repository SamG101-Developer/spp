module;
#include <spp/macros.hpp>

export module spp.asts.function_prototype_ast;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.annotation_utils;
import spp.analyse.utils.drop_utils;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.module_member_ast;
import spp.asts.sup_member_ast;
import spp.asts.mixins.visibility_enabled_ast;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_fn;
import spp.utils.types;
import llvm;
import std;

use_common(FunctionPrototypeAst);
use(spp::asts, struct AnnotationAst);
use(spp::asts, struct FunctionImplementationAst);
use(spp::asts, struct FunctionParameterGroupAst);
use(spp::asts, struct GenExpressionAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct PostfixExpressionOperatorFunctionCallAst);
use(spp::asts, struct SupPrototypeExtensionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, class Scope);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::codegen, LlvmFnWrapper);
use(spp::codegen, class Abi);

/// The prototype of a function: its name, parameters and
/// return type. The body is held in the implementation ast.
/// This is further inherited into the subroutine and coroutine
/// prototypes, which add additional analysis checks.
SPP_EXP_CLS struct spp::asts::FunctionPrototypeAst : Ast, ModuleMemberAst, SupMemberAst, mixins::VisibilityAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(FunctionPrototypeAst);

  /// Optional "!abstract_method" annotation, marking the
  /// function as abstract, so it must be implemented in
  /// subclasses.
  AnnotationAst *AbstractAnnotation;

  /// Optional "!virtual_method" annotation, marking the
  /// function as virtual, so it can be overridden in
  /// subclasses.
  AnnotationAst *VirtualAnnotation;

  /// Optional "!hot" or "!cold" annotation, marking the
  /// function as called frequently or infrequently, to guide
  /// optimisation.
  AnnotationAst *TemperatureAnnotation;

  /// Optional "!ffi" annotation. The function is not
  /// implemented because it binds to an ffi symbol, so the
  /// usual type checking rules can be suspended.
  AnnotationAst *FfiAnnotation;

  /// Optional "!conv" annotation, naming the convention the
  /// function is called with ("DeclaredAbi").
  AnnotationAst *ConvAnnotation;

  /// The convention "!conv" names, or "C" for an "!ffi" function
  /// with none. Null for the default ("spp"); read it through
  /// "codegen::AbiOf".
  Abi const *DeclaredAbi;

  /// Optional "!intrinsic" annotation. The function is
  /// specially implemented with llvm, so the usual type
  /// checking rules can be suspended.
  AnnotationAst *BuiltinAnnotation;

  /// Optional "!test" annotation, marking the function as a
  /// unit test. This forces extra analysis and makes it
  /// non-callable from s++ code.
  AnnotationAst *TestAnnotation;

  /// Optional "!always_inline", "!inline" or "!noinline"
  /// annotation, controlling whether the function is inlined
  /// (which, its "Builtin").
  AnnotationAst *InlineAnnotation;

  /// All annotations applied to this prototype, including the
  /// access modifiers, "!virtual_method", "!abstract_method"
  /// and "!hot"/"!cold".
  Vec<Unique<AnnotationAst>> Annotations;

  /// The optional "cmp" token, marking this as a compile-time
  /// function that can be evaluated in compile-time contexts.
  /// Only supported with subroutines, not coroutines, at
  /// present.
  Unique<TokenAst> TokCmp;

  /// The "fun" or "cor" keyword that starts the prototype.
  Unique<TokenAst> TokFun;

  /// The name of the function. Uniqueness is not strictly
  /// required, as overloading is supported.
  Shared<IdentifierAst> Name;

  /// The optional generic parameter group, omitted if the
  /// function does not use generics.
  Unique<GenericParameterGroupAst> GnParamGroup;

  /// The parameter group, which is always present.
  Unique<FunctionParameterGroupAst> FnParamGroup;

  /// The "->" token separating the parameters from the return
  /// type.
  Unique<TokenAst> TokArrow;

  /// The return type. This is required, and is never inferred
  /// from the expressions inside the function.
  Shared<TypeAst> ReturnType;

  /// In an instantiation, the return type by identity: the
  /// template's, with the bindings substituted once, which is what
  /// a call returns. Null in a template.
  TypeId InstanceReturnTypeId = nullptr;

  /// The body of the function, containing the code executed
  /// when it is called.
  Unique<FunctionImplementationAst> Impl;

  struct {
    Unique<FunctionImplementationAst> OriginalImpl;
  } Source;

  /// A function is its own scope, so record owned values that need to be
  /// dropped at the end of the closure.
  struct {
    Vec<analyse::utils::drop_utils::OwnedValue> End;
  } _Drops;

  FunctionPrototypeAst(
    decltype(Annotations) &&annotations,
    decltype(TokCmp) &&tok_cmp,
    decltype(TokFun) &&tok_fun,
    decltype(Name) name,
    decltype(GnParamGroup) &&generic_param_group,
    decltype(FnParamGroup) &&param_group,
    decltype(TokArrow) &&tok_arrow,
    decltype(ReturnType) return_type,
    decltype(Impl) &&impl);

  ~FunctionPrototypeAst() override;

  auto Stage1_PreProcess(Ast *ctx) -> void override;

  auto Stage2_GenTopLvlScopes(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage3_GenTopLvlAliases(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage4_ResolveDeclarations(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage5_LoadSupScopes(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage6_PreAnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage10_PreCodeGen(ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* override;

  auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* override;

  /// The linkage name an "!ffi" function is declared under:
  /// the "symbol" argument of its annotation, which is the
  /// name the shared library actually exports. An ffi function
  /// is never mangled the S++ way, because the definition it
  /// binds to was compiled by something else entirely
  /// (effectively: extern "C"): its annotation's "symbol", or
  /// the function's own name without one. None if this is not
  /// an ffi function.
  SPP_ATTR_NODISCARD auto GetFfiSymbolName() const -> Opt<Str>;

  /// The name an "!intrinsic" function is registered under
  /// ("std.mem.ops.drop"), as its annotation's "name" writes it.
  /// None if this is not an intrinsic.
  SPP_ATTR_NODISCARD auto GetIntrinsicName() const -> Opt<Str>;

  SPP_ATTR_NODISCARD auto GetLlvmFn() const -> Shared<LlvmFnWrapper>;

  /// The llvm context of the module this prototype was written
  /// in, which is the one module its definition may be emitted
  /// into. Stamped on during Stage10, whose walk visits every
  /// module with that module's own context.
  ///
  /// An instantiation minted after that walk carries no stamp
  /// of its own, so the answer is taken from the template it
  /// substitutes (see "GetNonGnImpl") - the template is
  /// what a substitution is registered against, and its
  /// module owns the pair. Without this, an instantiation
  /// first needed halfway through some other module's code
  /// generation would have its "llvm::Function" created in
  /// that module, making whichever caller got there first the
  /// accidental owner of the definition. Null if Stage10 has
  /// not run yet.
  SPP_ATTR_NODISCARD auto OwnerCtx() const -> LlvmCtx*;

  /// The scope this prototype's signature is read in: a substitution's own ("GenericSubstitution::ProtoScope", where
  /// its bindings and "Self" are), else the prototype's. Where a declaration made outside the walk is positioned.
  SPP_ATTR_NODISCARD auto GetDeclarationScope() const -> Scope*;

  auto DetachLlvmFnSlot() -> void;

  SPP_ATTR_NODISCARD SPP_ATTR_COLD auto PrintSignature(Str const &owner) const -> Str;

  /// One generic instantiation of this prototype: the scope it lives in and the substituted prototype itself, found
  /// again by the identity of the arguments it was built from ("ArgsId") - without which every resolution of the same
  /// call would mint a fresh, indistinguishable substitution, and the declaration generated for one would not be
  /// findable from another.
  struct GenericSubstitution {
    Unique<Scope> OwnedScope;
    Unique<FunctionPrototypeAst> Proto;
    bool IsConcrete = false;
    bool IsBodyAnalysed = false;

    /// The identity of the arguments ("Scope::ArgsIdOf"),
    /// which is what finds this instantiation again: "f[T=T]" called
    /// from two generic contexts is two instantiations, one per "T".
    TypeId ArgsId;

    /// Whether a call has been resolved to it. A substitution is
    /// built to check a call against one overload before it is
    /// known which overload the call makes; one no call chose is
    /// kept (it is found again for the same arguments, and what
    /// its analysis registered may point into its scope) but is
    /// never analysed, declared or emitted.
    bool IsRequired = false;

    /// The instantiation whose body asked for it; null for code
    /// no instantiation made.
    GenericSubstitution const *RequestedBy = nullptr;

    /// Where the call that first required it is, and the scope it was written
    /// in; null when it was required other than by a call.
    Shared<Ast const> RequiredAt;
    Scope *RequiredIn = nullptr;

    /// How many instantiations of its template its request passed
    /// through, itself included: "f[T]" asking for "f[Vec[T]]" is
    /// one deeper, however much else ran between them.
    std::size_t Depth = 1;

    /// The scope to position a scope manager on before running
    /// any stage over "Proto", and the scope every symbol this
    /// instantiation bound was registered into.
    SPP_ATTR_NODISCARD auto WalkScope() const -> Scope*;

    /// The prototype's own scope, one below "WalkScope". The
    /// mock block Stage1 builds superimposes a single function
    /// over a mock type, so the block has exactly the one child
    /// scope and it is this.
    SPP_ATTR_NODISCARD auto ProtoScope() const -> Scope*;

    /// The outermost instantiation whose request reaches this one through calls
    /// ("RequestedBy" while it was "RequiredAt" a call): its call is the one
    /// written by whoever asked for it all.
    SPP_ATTR_NODISCARD auto OutermostRequest() const -> GenericSubstitution const*;
  };

  /// File a built substitution against this prototype, not yet
  /// required ("GenericSubstitution::IsRequired").
  auto AddGnSubstitution(
    GenericSubstitution &&sub)
    -> GenericSubstitution&;

  /// Mark this prototype required when it is a substitution of a generic function ("GenericSubstitution::IsRequired"),
  /// and queue its template for the monomorphisation stage the first time. Called on whatever a call resolved to:
  /// nothing for a prototype that is no substitution.
  auto RequireGnSubstitution(Ast const *at = nullptr, Scope *in = nullptr) const -> void;

  /// Find the substitution of this prototype whose arguments have
  /// this identity ("GenericSubstitution::ArgsId"), required
  /// or not, or nullptr if there is not one yet. Reusing the match
  /// keeps a call site and the Stage10 declaration walk pointing at
  /// a single prototype object for a given instantiation.
  SPP_ATTR_NODISCARD auto FindGnSubstitution(
    TypeId args_id)
    -> GenericSubstitution*;

  /// Analyse the bodies of every instantiation registered
  /// against this prototype that has not been analysed yet.
  /// The scope manager is used for its global scope only -
  /// each instantiation is analysed through a manager rooted
  /// at its own scope.
  auto AnalysePendingGnSubstitutions(ScopeManager *sm, CompilerMetaData *meta) -> void;

  /// Analyse this prototype ahead of the stage 7 walk, if the walk has not reached it yet: a comp-time fold run in
  /// stage 7 ("[x; f()]", "A[f()]") resolves the callee's body, which only holds what stage 7 desugars ("1 + 2" as
  /// "1.add(2)") once it has been analysed. The prototype is walked from its own position in the scope tree, with
  /// metadata of its own, so its scopes are built where the walk would build them, and the walk skips it on reaching
  /// it. One still being analysed (a body folding a call to itself) cannot be resolved, so "site" is raised as
  /// non-constant.
  auto AnalyseAhead(
    Ast const &site, ScopeManager const *sm, CompilerMetaData const *meta) -> void;

  static auto AnalysePendingDefaults(ScopeManager *sm) -> void;
  static auto ClearPendingDefaults() -> void;

  auto SetNonGnImpl(FunctionPrototypeAst *impl) -> void;

  SPP_ATTR_NODISCARD auto GetNonGnImpl() const -> FunctionPrototypeAst*;

  /// The instantiation whose body is being analysed
  /// ("AnalysePendingGnSubstitutions"), which is what requests
  /// any instantiation made meanwhile; null for none. Instances
  /// are drained from a queue, not nested on the stack, so this
  /// is how a chain of them is followed ("RequestedBy").
  SPP_ATTR_NODISCARD static auto AnalysingGnSubstitution() -> GenericSubstitution const*;

  auto MarkAsAnnotation() -> void;

  SPP_ATTR_NODISCARD auto GetAnnotationInfo() const -> analyse::utils::annotation_utils::AnnotationInfo*;

  virtual auto GenerateLlvmDeclaration(
    ScopeManager *sm,
    CompilerMetaData *meta,
    LlvmCtx *ctx)
    -> Shared<LlvmFnWrapper>;

  virtual auto IsCoroutine() const -> bool = 0;

  /// Whether code generation makes a coroutine (a frame, a generator handed back): a "GenOnce" coroutine is generated
  /// as a subroutine returning what it yields, its one "gen" the return ("CoroutinePrototypeAst").
  SPP_ATTR_NODISCARD virtual auto LowersToCoroutine() const -> bool;

  /// The return type code generation declares and returns: "ReturnType", except a "GenOnce" coroutine's yield type.
  SPP_ATTR_NODISCARD virtual auto LoweredReturnType() const -> Shared<TypeAst>;

  /// A copy of the prototype without its body (the empty one a
  /// prototype is made with), as an instantiation is made: it takes
  /// the template's pristine body ("Source.OriginalImpl") when its
  /// own body is analysed, so the analysed one is not copied only to
  /// be thrown away.
  SPP_ATTR_NODISCARD virtual auto CloneSignature() const -> Unique<FunctionPrototypeAst> = 0;

protected:
  /// Stage 7 of the signature: the parameters, return type and generic parameters, leaving the function's scope
  /// open for the body.
  auto _AnalyseSignature(ScopeManager *sm, CompilerMetaData *meta) -> void;

  /// What a kind of function checks of its body, before and after it is analysed, in the body's context ("EnterFn").
  virtual auto _BeforeBody(ScopeManager *sm, CompilerMetaData *meta) -> void;

  virtual auto _AfterBody(ScopeManager *sm, CompilerMetaData *meta) -> void;

  /// What a kind of function emits before its parameters, its body, and after the body, in stage 11; the defaults
  /// are a subroutine's (nothing; the implementation; the end's drops and a terminator).
  virtual auto _EmitPrologue(ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void;

  virtual auto _EmitBody(ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void;

  virtual auto _EmitEpilogue(
    llvm::BasicBlock &entry_bb, ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void;

  /// The return type a body is checked against and coerced into ("ret", the "ReturnType" or the "LoweredReturnType"):
  /// the qualified name, as written.
  SPP_ATTR_NODISCARD static auto _EnclosingRetType(ScopeManager const &sm, TypeAst const &ret) -> Shared<TypeAst>;

  /// Called by "Stage8_CheckMemory" once the parameters are checked and before the body is, in the function's scope:
  /// what holds at the function's start. Nothing for a subroutine; a coroutine records what its frame owns there.
  virtual auto Stage8_AfterParams(
    ScopeManager *sm, CompilerMetaData *meta) -> void;

  /// The memory check of the parameters, "Stage8_AfterParams", the body, and the body's end (unless nothing written in
  /// S++ is there to consume the parameters, or the body diverges), in the function's scope. Shared by the prototype
  /// and each of its generic instantiations, so neither misses a step the other takes.
  auto _CheckBodyMemory(
    ScopeManager *sm, CompilerMetaData *meta) -> void;

  /// What "Clone" copies besides the children it constructs the copy from: the analysed annotation state, the
  /// original body, the context, scope and lowered function, and the variadic pack type. Re-parents the copy's
  /// annotations onto it.
  auto _CloneStateInto(FunctionPrototypeAst &ast, bool with_body = true) const -> void;

  /// Using a list because there are times that the collection
  /// is iterated whilst being appended to.
  std::list<GenericSubstitution> _GnSubstitutions;

  /// The substitutions by the identity of their arguments
  /// ("GenericSubstitution::ArgsId"), into "_GnSubstitutions",
  /// whose elements a list never moves.
  Map<TypeId, GenericSubstitution*> _GnSubstitutionsById;

  /// On an instantiation, its own record in its template's
  /// "_GnSubstitutions"; null on anything else.
  GenericSubstitution *_OwnGnSubstitution = nullptr;

  FunctionPrototypeAst *_NonGnImpl;

  /// How far stage 7 has got with this prototype; an instantiation is analysed on its own clone, so it is not copied.
  enum class _Stage7Progress { kPending, kAnalysing, kAnalysedAhead, kDone } _Stage7 = _Stage7Progress::kPending;

  /// Step the walk over this prototype's scopes when "AnalyseAhead" has already analysed it, returning whether it
  /// did. The start of each subclass's stage 7.
  auto _SkipIfAnalysedAhead(
    ScopeManager *sm) -> bool;

  /// The LLVM generated function for this prototype. This is
  /// set during the first pass of code generation, and used
  /// for further codegen in the second pass (function calls
  /// etc). Double shared pointer for altering the value, and
  /// updating in cloned ASTs that share this target.
  Shared<Shared<LlvmFnWrapper>> _LlvmFn;

  /// The context of the module this prototype belongs to; read
  /// it through "OwnerCtx". Never set on a clone, because a
  /// clone is not written in any module - it is reached
  /// through the template it substitutes.
  LlvmCtx *_OwnerCtx;

  Unique<analyse::utils::annotation_utils::AnnotationInfo> _AnnotationInfo;

  inline static Vec<Pair<FunctionPrototypeAst*, bool>> _PendingDefaults = {};

  SPP_ATTR_NODISCARD auto _DeduceMockClsType() const -> Shared<TypeAst>;

  /// Swap an "!intrinsic" function's parsed body for the
  /// lowered one that dispatches into "kBuiltinFuncs". Done
  /// for the prototype itself in Stage6, and any generic
  /// substitutions of it. The scope manager must be positioned
  /// on this prototype's own scope.
  auto _InstallLoweredImpl(ScopeManager *sm) -> void;

  /// Mint the destructor an instantiation of a builtin will call,
  /// if "sub_proto" (the instantiation just analysed) is a builtin
  /// whose lowering destroys one of its generics (its table entry's
  /// "DropsGn"), or reads the vtable two of them name ("VtableGns",
  /// "dyn_dispatch::RequireVtableFor"). Nothing else needs this: an ordinary body
  /// names what it calls, and analysing it instantiates those, but
  /// a builtin has no S++ body at all - see
  /// "drop_utils::EnsureDropInstantiated". "tm" must be positioned
  /// inside the instantiation's own scope, where its generics are
  /// bound.
  static auto _EnsureBuiltinRequirements(
    FunctionPrototypeAst const &sub_proto, ScopeManager &tm,
    CompilerMetaData *meta, Ast const *at) -> void;

  SPP_ATTR_NODISCARD auto _IsPureGn(
    ScopeManager *sm, CompilerMetaData *meta, LlvmCtx const *ctx) const
    -> Tup<bool, llvm::Type*, Vec<llvm::Type*>>;

  /// Emit the body of every instantiation registered against
  /// this prototype into "ctx", the module owning this
  /// prototype - the walk that reached it came from there.
  /// Both exits from "Stage11_CodeGen" run this, because a
  /// template emits nothing of its own but is exactly where
  /// the instantiations that do are registered.
  auto _CodeGenGnSubstitutions(
    ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::FunctionPrototypeAst)
