module;
#include <spp/macros.hpp>

export module spp.asts.function_prototype_ast;
import spp.analyse.scopes.instances;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.annotation_utils;
import spp.analyse.utils.on_demand;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.module_member_ast;
import spp.asts.sup_member_ast;
import spp.asts.mixins.visibility_enabled_ast;
import spp.asts.utils.declared_type;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_fn;
import spp.utils.types;
import llvm;
import std;

use_common(FunctionPrototypeAst);
use(spp::asts, struct AnnotationAst);
use(spp::asts, struct FunctionImplementationAst);
use(spp::asts, struct FunctionParameterGroupAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct SupPrototypeExtensionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::utils::body_facts, struct BodyFacts);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::codegen, LlvmFnWrapper);
use(spp::codegen, class Abi);

/// The prototype of a function: its name, parameters and
/// return type. The body is held in the implementation ast.
/// This is further inherited into the subroutine and coroutine
/// prototypes, which add additional analysis checks.
SPP_EXP_CLS struct spp::asts::FunctionPrototypeAst : Ast, ModuleMemberAst, SupMemberAst, mixins::VisibilityAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS_NEVER_CLONED(FunctionPrototypeAst);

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
  utils::DeclaredType ReturnType;

  /// The body of the function, containing the code executed
  /// when it is called.
  Unique<FunctionImplementationAst> Impl;

  FunctionPrototypeAst(
    decltype(Annotations) &&annotations,
    decltype(TokCmp) &&tok_cmp,
    decltype(TokFun) &&tok_fun,
    decltype(Name) name,
    decltype(GnParamGroup) &&generic_param_group,
    decltype(FnParamGroup) &&param_group,
    decltype(TokArrow) &&tok_arrow,
    Shared<TypeAst> return_type,
    decltype(Impl) &&impl);

  ~FunctionPrototypeAst() override;

  auto PreProcess(Opt<Ast&> ctx) -> void override;

  auto DeclareNames(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto PreCodeGen(ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* override;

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
  /// into. Stamped on during pre-codegen, whose walk visits every
  /// module with that module's own context.
  ///
  /// An instantiation minted after that walk carries no stamp
  /// of its own, so the answer is taken from the template it
  /// substitutes (see "Template") - the template is
  /// what a substitution is registered against, and its
  /// module owns the pair. Without this, an instantiation
  /// first needed halfway through some other module's code
  /// generation would have its "llvm::Function" created in
  /// that module, making whichever caller got there first the
  /// accidental owner of the definition. Null if pre-codegen has
  /// not run yet.
  SPP_ATTR_NODISCARD auto OwnerCtx() const -> LlvmCtx*;

  auto DetachLlvmFnSlot() -> void;

  SPP_ATTR_NODISCARD SPP_ATTR_COLD auto PrintSignature(Str const &owner) const -> Str;

  /// For a template, its instantiations by the identity of their arguments, in
  /// the compile's store ("InstanceStore::Of"). A clone has none.
  analyse::scopes::InstanceList<analyse::scopes::FnInstance> *Instances = nullptr;

  /// Make this the prototype of "made".
  auto SetInstance(analyse::scopes::FnInstance &made) -> void;

  /// Mark this prototype required when it is an instance of a generic function ("FnInstance::IsRequired"),
  /// and queue it in "store" for the monomorphisation stage the first time. Called on whatever a call resolved to:
  /// nothing for a prototype that is no instance.
  auto RequireInstance(analyse::scopes::InstanceStore &store, Opt<Ast const&> at = Nullopt) const -> void;

  /// Analyse the body of "made", a concrete instance of this
  /// prototype. The scope manager is used for its global scope
  /// only: the body is analysed through one rooted at the
  /// instance's own scope.
  auto AnalyseInstance(
    analyse::scopes::FnInstance &made, ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Analyse this prototype now, if analysis has not reached it
  /// yet: a comp-time fold run in analysis ("[x; f()]", "A[f()]")
  /// resolves the callee's body, which only holds what analysis
  /// desugars ("1 + 2" as "1.add(2)") once it has been analysed.
  /// Analysis finds it done on reaching it. One still being
  /// analysed (a body folding a call to itself) cannot be
  /// resolved, so "site" is raised as non-constant.
  auto QueryBody(
    Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// The types the signature is written with, asked for by what is about to
  /// compare or copy it: its parameters, declared in its scope, and its return
  /// type. Nothing on an instantiation, which is made with its own.
  auto QueryTypes() const -> void;

  /// Check that every overload declared beside this one has its visibility,
  /// and make it the one the set's symbol reads. Once annotations are applied.
  auto CheckOverloadVisibility() const -> void;

  /// This function's signature, asked for at "site" by what is about to read
  /// it ("SupPrototypeExtensionAst::QuerySignature").
  auto QuerySignature(
    Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) const -> void;

  /// Raised at "site" (E3) if the types are being worked out now: a call there
  /// has chosen this function, so they need themselves. One only considered may
  /// be ("QuerySignature"), and one being checked against its other overloads
  /// has its types.
  auto RequireTypes(Ast const &site, ScopeManager const &sm) const -> void;

  /// What "QuerySignature" runs, in the "$" mock block's scope: the types
  /// checked against their constraints, no other overload taking the same calls,
  /// "Self" read into the parameters, "Void" ones removed, and a builtin's body
  /// put in.
  auto SettleSignature(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Check the parameters' defaults now, if this function's analysis has not
  /// reached them: a call that can leave one out ("site") analyses a copy, and
  /// a bad one is an error where it is written, not of the call. Nothing for
  /// ones being checked now, or before values can be read.
  auto QueryDefaults(
    Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// The prototype this is an instance of, or itself.
  SPP_ATTR_NODISCARD auto Template() const -> FunctionPrototypeAst*;

  /// The facts of its body, once analysis has run
  /// ("CompilerMetaData::Facts").
  SPP_ATTR_NODISCARD auto Facts() const -> BodyFacts*;

  /// The instantiation whose body is being analysed
  /// ("AnalyseInstance"), which is what requests
  /// any instantiation made meanwhile; null for none. Instances
  /// are drained from a queue, not nested on the stack, so this
  /// is how a chain of them is followed ("RequestedBy").
  SPP_ATTR_NODISCARD static auto AnalysingInstance() -> analyse::scopes::FnInstance const*;

  auto MarkAsAnnotation(AnnotationAst &definition) -> void;

  SPP_ATTR_NODISCARD auto GetAnnotationInfo() const -> analyse::utils::annotation_utils::AnnotationInfo*;

  virtual auto GenerateLlvmDeclaration(
    ScopeManager &sm,
    LlvmCtx &ctx)
    -> Shared<LlvmFnWrapper>;

  virtual auto IsCoroutine() const -> bool = 0;

  /// What a "GenOnce" coroutine yields, generated as a "retcon.once" ramp returning it with its continuation
  /// ("codegen::EmitOncePrologue"); null for any other function.
  SPP_ATTR_NODISCARD virtual auto OnceYieldType() const -> Shared<TypeAst>;

  /// A copy of the prototype without its body (the empty one a
  /// prototype is made with), as an instantiation is made: it takes
  /// the template's body as written ("_WrittenImpl") when its own
  /// is analysed.
  SPP_ATTR_NODISCARD virtual auto CloneSignature() const -> Unique<FunctionPrototypeAst> = 0;

protected:
  /// Analysis of the signature, in the function's scope: the parameters, return
  /// type and generic parameters.
  auto _AnalyseSignature(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The "$" mock block around it; null for one made to call a value through.
  SPP_ATTR_NODISCARD auto _MockBlock() const -> SupPrototypeExtensionAst*;

  /// What a kind of function checks of its body, before and after it is analysed, in the body's context ("EnterFn").
  virtual auto _BeforeBody(ScopeManager &sm, CompilerMetaData &meta) -> void;

  virtual auto _AfterBody(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// What a kind of function emits before its parameters, its body, and after
  /// the body, in code generation; the defaults are a subroutine's (nothing;
  /// the implementation; the end's drops and a terminator).
  virtual auto _EmitPrologue(ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> void;

  virtual auto _EmitBody(ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> void;

  virtual auto _EmitEpilogue(
    llvm::BasicBlock &entry_bb, ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> void;

  /// Make this the function "meta" is in ("CompilerMetaData::EnterFn"), for its
  /// body in analysis, the memory check and code generation. "sm" is in its
  /// scope. The return type in it has "Self" read as the enclosing type, so
  /// nothing in the body does that again.
  auto _EnterBody(ScopeManager &sm, CompilerMetaData &meta) const -> void;

  /// The memory check of the parameters, the body, and the body's end (unless nothing written in
  /// S++ is there to consume the parameters, or the body diverges), in the function's scope. Shared by the prototype
  /// and each of its generic instantiations, so neither misses a step the other takes.
  auto _CheckBodyMemory(
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// What "CloneSignature" copies besides the children it constructs the copy from: what the annotations marked, the
  /// context, scope and lowered function. The annotations themselves are the template's, analysed there.
  auto _CloneStateInto(FunctionPrototypeAst &ast) const -> void;

  /// Whether a call can need an instantiation of this: one with generic parameters or a variadic one, or any method,
  /// which is compiled for each type it is called on ("overload_resolution::PinSelfToReceiver"). Asked in its scope.
  SPP_ATTR_NODISCARD auto _CanHaveInstances(Scope const &scope) const -> bool;

  /// The body as written, which each instantiation is a copy of: kept as
  /// analysis is about to analyse "Impl", where there can be any
  /// ("_CanHaveInstances"). Null otherwise, and for a builtin, whose body is
  /// not written in S++.
  Unique<FunctionImplementationAst> _WrittenImpl;

  /// On an instantiation, its own record; null on anything else.
  analyse::scopes::FnInstance *_Instance = nullptr;

  /// What analysis worked out about the signature (its parameters)
  /// and the body. A clone starts with none.
  Unique<BodyFacts> _Facts;

  /// The types it is written with ("QueryTypes").
  analyse::utils::on_demand::DeclPart _TypesPart;

  auto _AnalyseTypes(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The body's analysis, "_AnalyseBody". An instantiation is analysed on its own
  /// clone, so it is not copied.
  analyse::utils::on_demand::DeclPart _BodyPart;

  /// The parameters' defaults, each checked against its parameter.
  analyse::utils::on_demand::DeclPart _DefaultsPart;

  auto _AnalyseDefaults(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The signature's last checks, then the body.
  auto _AnalyseBody(ScopeManager &sm, CompilerMetaData &meta) -> void;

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

  SPP_ATTR_NODISCARD auto _DeduceMockClsType() const -> Shared<TypeAst>;

  /// Swap an "!intrinsic" function's parsed body for the
  /// lowered one that dispatches into "kBuiltinFuncs". Done
  /// for the prototype itself in "SettleSignature", and any generic
  /// substitutions of it. The scope manager must be positioned
  /// on this prototype's own scope.
  auto _InstallLoweredImpl(ScopeManager &sm) -> void;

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
    CompilerMetaData &meta, Opt<Ast const&> at) -> void;

  SPP_ATTR_NODISCARD auto _IsPureGn(
    ScopeManager &sm, LlvmCtx const &ctx) const
    -> Tup<bool, llvm::Type*, Vec<llvm::Type*>>;

  /// Emit the body of every instantiation registered against
  /// this prototype into "ctx", the module owning this
  /// prototype - the walk that reached it came from there.
  /// Both exits from "CodeGen" run this, because a
  /// template emits nothing of its own but is exactly where
  /// the instantiations that do are registered.
  auto _CodeGenInstances(
    ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> void;

  /// The scope this declaration opened ("GetAstScope").
  Scope *_Scope = nullptr;

  auto _ScopeSlot() -> Scope** override;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::FunctionPrototypeAst)
