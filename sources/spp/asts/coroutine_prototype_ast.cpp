module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>
#include <spp/codegen/macros.hpp>

module spp.asts.coroutine_prototype_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.annotation_utils;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.annotation_ast;
import spp.asts.function_implementation_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_coros;
import spp.codegen.llvm_debug;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CoroutinePrototypeAst::CoroutinePrototypeAst(
  decltype(Annotations) &&annotations,
  decltype(TokCmp) &&tok_cmp,
  decltype(TokFun) &&tok_fun,
  decltype(Name) name,
  decltype(GnParamGroup) &&generic_param_group,
  decltype(FnParamGroup) &&param_group,
  decltype(TokArrow) &&tok_arrow,
  decltype(ReturnType) return_type,
  decltype(Impl) &&impl) :
  FunctionPrototypeAst(
    std::move(annotations), std::move(tok_cmp), std::move(tok_fun), std::move(name),
    std::move(generic_param_group), std::move(param_group), std::move(tok_arrow),
    std::move(return_type), std::move(impl)),
  _IsOnce(false),
  _YieldType(nullptr),
  _SendRef(nullptr) {
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokFun, SppTokenType::KW_COR, "cor");
}

spp::asts::CoroutinePrototypeAst::~CoroutinePrototypeAst() = default;

auto spp::asts::CoroutinePrototypeAst::Clone() const -> Unique<Ast> {
  return _CloneWithImpl(AstClone(Impl));
}

auto spp::asts::CoroutinePrototypeAst::CloneSignature() const -> Unique<FunctionPrototypeAst> {
  return _CloneWithImpl(nullptr);
}

auto spp::asts::CoroutinePrototypeAst::_CloneWithImpl(
  decltype(Impl) &&impl) const -> Unique<CoroutinePrototypeAst> {
  IMPORT_UTILS;
  // A signature-only clone (an instantiation) takes no copy of the template's body snapshot.
  const auto with_body = impl != nullptr;
  auto ast = MakeUnique<CoroutinePrototypeAst>(
    AstCloneVec(Annotations),
    nullptr, // "cmp cor" is not syntactically allowed.
    AstClone(TokFun),
    AstClone(Name),
    AstClone(GnParamGroup),
    AstClone(FnParamGroup),
    AstClone(TokArrow),
    AstClone(ReturnType),
    std::move(impl));
  _CloneStateInto(*ast, with_body);
  ast->_OwnedAtStart = _OwnedAtStart;
  return ast;
}

auto spp::asts::CoroutinePrototypeAst::Stage8_AfterParams(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Calling a coroutine stores its parameters and parks before the body runs (generators are lazy), so a generator
  // dropped unresumed is destroyed here, owning every parameter it took by value.
  IMPORT_UTILS;
  _OwnedAtStart = drop_utils::OwnedAtSuspend(*this, sm, meta);
}

auto spp::asts::CoroutinePrototypeAst::_BeforeBody(
  ScopeManager &sm, CompilerMetaData &) -> void {
  // Check the return type superimposes the generator type, before the body reads its yield type.
  IMPORT_UTILS;
  const auto gen = marker_sups::FindGenSup(
    TypeRef::Of(*ReturnType, *sm.CurrentScope), *sm.CurrentScope, *ReturnType,
    [&] { return sm.CurrentScope->FindTypeSymbol(FromPtr(ReturnType.get()))->FqName(); }, "coroutine return type");
  marker_sups::EnforceYieldTypeWithoutGenDone(gen, *sm.CurrentScope, *ReturnType, "coroutine return type");
  _IsOnce = marker_sups::IsGenOnce(gen, *sm.CurrentScope);
  _YieldType = marker_sups::GenYieldOf(gen).AstIn(*sm.CurrentScope);
  _SendRef = MakeShared<TypeRef>(marker_sups::GenSendOf(gen, *sm.CurrentScope));
}

auto spp::asts::CoroutinePrototypeAst::_AfterBody(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // A "GenOnce" yields exactly once, and gives back what it yields: a body that can reach its end without a "gen"
  // has nothing to give there. Asked as the lowered function will run it: a subroutine, whose "gen" is its return.
  IMPORT_UTILS;
  if (_IsOnce and not (FfiAnnotation or BuiltinAnnotation or AbstractAnnotation)) {
    meta.EnclosingFnKind = meta::FnKind::kSubroutine;
    const auto can_finish = not Impl->Diverges(sm, meta);
    meta.EnclosingFnKind = meta::FnKind::kCoroutine;
    RaiseIf<SppGenOnceFinishesWithoutYieldingError>(can_finish, ERR_ARGS(*Impl->FinalMember()));
  }
}

auto spp::asts::CoroutinePrototypeAst::_EmitPrologue(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void {
  if (_IsOnce) { return; }

  // The coroutine "boot", before the parameters (stored into the frame): what resuming or destroying the generator
  // checks its functions against (its own generator type), then the frame.
  IMPORT_UTILS;
  const auto llvm_func_target = GetLlvmFn()->Target;
  const auto gen_sup = marker_sups::FindGenSup(
    TypeRef::Of(*ReturnType, *sm.CurrentScope), *sm.CurrentScope, *ReturnType,
    [&] { return ReturnType; }, "coroutine return type");
  codegen::StampCfiCoroutine(*llvm_func_target, gen_sup);
  meta.LlvmGenerator = codegen::EmitGenPrologue(
    *llvm_func_target, codegen::GetLlvmTypeOf(TypeRef::Of(*_YieldType, *sm.CurrentScope), ctx),
    codegen::GetLlvmTypeOf(*_SendRef, ctx), ctx);
}

auto spp::asts::CoroutinePrototypeAst::_EmitBody(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void {
  if (_IsOnce) {
    FunctionPrototypeAst::_EmitBody(sm, meta, ctx);
    return;
  }

  // Destroyed before it was ever resumed, the frame still owns every parameter it took by value, so its destroy
  // edge drops them ("_OwnedAtStart") before the frame's cleanup.
  codegen::EmitGenStart(
    *meta.LlvmGenerator, [&] { codegen::EmitSuspendDestroy(_OwnedAtStart, *this, sm, meta, ctx); }, ctx);

  // An abstract coroutine has no body to run.
  if (not AbstractAnnotation) { Impl->Stage11_CodeGen(sm, meta, ctx); }
}

auto spp::asts::CoroutinePrototypeAst::_EmitEpilogue(
  llvm::BasicBlock &entry_bb, ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void {
  if (_IsOnce) {
    FunctionPrototypeAst::_EmitEpilogue(entry_bb, sm, meta, ctx);
    _DeclareBorrowedYieldStorage();
    return;
  }

  // "Gen"/"GenOnce" lower to the bare handle; a class superimposing one of them carries it in its first field.
  IMPORT_UTILS;
  const auto ret_type_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(ReturnType.get()));
  const auto handle_field = type_predicates::IsTypeGenerator(
    TypeRef::ForKindCheck(*ret_type_sym, *sm.CurrentScope), *sm.CurrentScope)
    ? Nullopt
    : Opt<unsigned>(codegen::GetPhysicalFieldIndex(*ret_type_sym->LlvmInfo, 0));
  codegen::EmitOwnedDrops(*sm.CurrentScope, _Drops.End, *this, sm, meta, ctx);
  codegen::EmitGenEpilogue(*meta.LlvmGenerator, handle_field, ctx);
}

auto spp::asts::CoroutinePrototypeAst::IsCoroutine() const -> bool {
  return true;
}


auto spp::asts::CoroutinePrototypeAst::GenerateLlvmDeclaration(
  ScopeManager &sm, codegen::LlvmCtx &ctx) -> Shared<codegen::LlvmFnWrapper> {
  auto llvm_fn = FunctionPrototypeAst::GenerateLlvmDeclaration(sm, ctx);
  if (_IsOnce) { _ForceInlineBorrowedYield(); }
  return llvm_fn;
}

auto spp::asts::CoroutinePrototypeAst::LowersToCoroutine() const -> bool {
  // A "GenOnce" is generated as a subroutine returning what it yields: nothing ever resumes it, so there is no frame
  // to build and no generator to hand back, and the one "gen" it runs is a "ret".
  // Todo: A body that holds a guard across its "gen" is miscompiled as one. The guard is meant to be dropped after the
  //  caller is done with the yielded value - an unlocking guard keeps the lock held while the caller holds the borrow -
  //  but once the "gen" reads as the return, everything the scope owns is dropped on the way out of it, so the
  //  release happens before the caller ever sees the value. Declining to lower such a body is not the answer on its
  //  own: nothing at a call site resumes an unlowered "GenOnce", reads its yield slot, or destroys its frame, so the
  //  caller is handed a raw handle typed as the value. Fixing this means implementing that path, and binding the frame
  //  to the caller's scope so the guard is dropped when it ends. "std::threading" avoids the shape entirely - see the
  //  closure-scoped locks ("with_lock").
  return not _IsOnce;
}

auto spp::asts::CoroutinePrototypeAst::LoweredReturnType() const -> Shared<TypeAst> {
  return _IsOnce ? _YieldType : ReturnType;
}

auto spp::asts::CoroutinePrototypeAst::_ForceInlineBorrowedYield() const -> void {
  // A "GenOnce" that yields a borrow hands back the address of something the body built, and a body that yields a
  // view over its argument ("fwd_ref", "slice_ref") has nowhere to build it but its own frame. That was sound while
  // this was a coroutine, because the frame is elided into the caller's and outlives the yield; it is not sound once
  // the same body is an ordinary call, whose frame dies at the return.
  //
  // Forcing the inline gives the storage back to the caller, which is where the borrow's lifetime says it belongs.
  // It also restores the code that is meant to come out of one of these: the view is promoted out of memory
  // entirely, leaving the pointer it was built from, so "arr.eq" is the "memcmp" it reads as rather than a chain of
  // calls through a struct. Left out of line, the stores into the view are deleted as writes to a dying frame, and
  // what remains is an empty function returning a dangling pointer.
  if (_YieldType == nullptr or _YieldType->GetConvention() == nullptr) { return; }
  const auto llvm_func = GetLlvmFn();
  if (llvm_func == nullptr or llvm_func->Target == nullptr) { return; }
  // Over a written "!no_inline": the yielded borrow is unsound without it, and LLVM rejects a function both.
  llvm_func->Target->removeFnAttr(llvm::Attribute::NoInline);
  llvm_func->Target->addFnAttr(llvm::Attribute::AlwaysInline);
}

auto spp::asts::CoroutinePrototypeAst::_DeclareBorrowedYieldStorage() const -> void {
  // The other half of "_ForceInlineBorrowedYield", and it has to come after the body exists rather than beside the
  // attribute, because there are no allocas to describe until the body is generated.
  //
  // Inlining moves the body's allocas into the caller's frame, which is the point, but the inliner brackets each one
  // it moves with lifetime markers scoped to the inlined body - and that scope ends at exactly the return the yielded
  // borrow has to outlive. The caller then reads storage llvm has been told is dead, and the loads fold to undef.
  //
  // So the storage is given a lifetime here instead: a start and no end, saying it lives for as long as whatever
  // frame it ends up in. The inliner leaves an alloca alone once the alloca describes itself ("no need to add
  // redundant, less accurate markers"), which is what stops it narrowing them again. The cost is that these slots
  // cannot be reused for anything else in the caller: a few bytes of frame against a miscompile.
  if (_YieldType == nullptr or _YieldType->GetConvention() == nullptr) { return; }
  const auto llvm_func = GetLlvmFn();
  if (llvm_func == nullptr or llvm_func->Target == nullptr or llvm_func->Target->isDeclaration()) { return; }

  auto &entry = llvm_func->Target->getEntryBlock();
  auto allocas = Vec<llvm::AllocaInst*>();
  for (auto &inst : entry) {
    if (auto *const alloca = llvm::dyn_cast<llvm::AllocaInst>(&inst); alloca != nullptr) {
      allocas.emplace_back(alloca);
    }
  }

  auto builder = llvm::IRBuilder<>(&entry, entry.begin());
  for (auto *const alloca : allocas) {
    builder.SetInsertPoint(alloca->getNextNode());
    builder.CreateLifetimeStart(alloca);
  }
}

SPP_MOD_END
